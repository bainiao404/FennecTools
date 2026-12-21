package com.fennectools.feature.workspace

import com.fennectools.core.workspace.*

import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.material3.MaterialTheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.semantics.SemanticsActions
import androidx.compose.ui.test.onFirst
import androidx.compose.ui.test.assertIsEnabled
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.assertIsNotEnabled
import androidx.compose.ui.test.junit4.createComposeRule
import androidx.compose.ui.test.assertCountEquals
import androidx.compose.ui.test.longClick
import androidx.compose.ui.test.swipe
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performScrollTo
import androidx.compose.ui.test.performSemanticsAction
import androidx.compose.ui.test.performTextClearance
import androidx.compose.ui.test.performTextInput
import androidx.compose.ui.test.performTouchInput
import androidx.compose.ui.test.printToLog
import androidx.compose.ui.unit.dp
import androidx.test.ext.junit.runners.AndroidJUnit4
import com.fennectools.core.designsystem.MiTheme
import com.fennectools.feature.touchpad.TouchpadConfig
import com.fennectools.feature.touchpad.TouchpadGestureArea
import com.fennectools.core.protocol.Capabilities
import com.fennectools.core.protocol.CustomHotkey
import com.fennectools.core.protocol.HotkeyStep
import com.fennectools.core.protocol.InputChannel
import com.fennectools.core.protocol.InputEvent
import com.fennectools.core.protocol.ProtocolConsts
import java.util.concurrent.CopyOnWriteArrayList
import org.json.JSONObject
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith

/**
 * 工作台画布 androidTest（0.10.0；0.11.0 补文本组件，0.11.1 实时同步；0.18.0 适配
 * sealed 组件模型；0.19.0 添加流程现代化——统一属性面板实时回写替代确认制弹层、
 * 缩放手柄替代滑杆行、picker 预览卡/chip 化）：
 * - 运行态渲染：触摸板槽位按方案几何落位（默认方案=底部全宽）
 * - 点按组件发送：预置→HotkeyTrigger、自定义→HotkeyKeys、文本→弹层实时同步（TEXT/KEY 退格）
 * - caps 门控灰显不发；触发反馈单回调透传（音效/震动两通道一并、空反馈零回调）
 * - 编辑态：拖动/缩放手柄→草稿几何变化、picker 放置（先放置后配置+手势组件自动弹属性
 *   面板）、属性面板改绑定/形状/灵敏度/反馈实时回写、组件数上限守卫
 *
 * 触摸板手势表面以假槽位注入（画布模块不依赖 feature-touchpad，真手势回归在
 * feature/touchpad 的 TouchpadScrollGestureTest + 真机 E2E 覆盖）。
 */
@RunWith(AndroidJUnit4::class)
class WorkspaceScreenTest {

    private class RecordingChannel : InputChannel {
        val events = CopyOnWriteArrayList<InputEvent>()
        override val capabilities = Capabilities(textInject = false, clipboard = false, macros = false, consumer = false)
        override fun send(event: InputEvent) {
            events.add(event)
        }
    }

    private companion object {
        const val FAKE_TP_TAG = "fake_touchpad_slot"
        const val CUSTOM_ID = 77L
        val CAPS_FULL = Capabilities(
            textInject = true, clipboard = false,
            macros = true, consumer = true, customKeys = true, gamepad = true,
        )
        val CAPS_NONE = Capabilities(
            textInject = false, clipboard = false,
            macros = false, consumer = false, customKeys = false,
        )

        /** 0.22.0 按住式手柄键能力（bit7）：CAPS_FULL 之上追加，gamepadBtn 门控用。 */
        val CAPS_GAMEPAD_BTN = CAPS_FULL.copy(gamepadBtn = true)

        /** 0.35.0 剪贴板快捷粘贴能力（bit12）。 */
        val CAPS_CLIPBOARD = CAPS_FULL.copy(clipboardTables = true)

        /** 0.36.0 文件夹映射能力（bit14）。 */
        val CAPS_FOLDER = CAPS_FULL.copy(folder = true)

        /** 0.42.0 画布磁贴板能力（bit18）。 */
        val CAPS_TILES = CAPS_FULL.copy(tiles = true)

        // testTag 值与 0.17.0 及之前完全一致（widgetTag 运行时生成同值，此处镜像字面量便于断言）
        fun presetTag(presetId: Long) = "workspace_btn_preset_$presetId"
        fun customTag(id: Long) = "workspace_btn_custom_$id"
        fun textTag() = "workspace_btn_text_1"
        fun gamepadTag(buttonId: Long) = "workspace_btn_gamepad_$buttonId"
        fun knobTag(id: Long) = "workspace_btn_knob_$id"
        fun wheelTag(id: Long) = "workspace_btn_wheel_$id"
        fun joystickTag(id: Long) = "workspace_btn_joystick_$id"
        fun clipboardTag(id: Long) = "workspace_btn_clipboard_$id"
        fun folderTag(id: Long) = "workspace_btn_folder_$id"
        fun tileBoardTag(id: Long) = "workspace_btn_tileboard_$id"
    }

    /** 测试方案：触摸板底部全宽 + 预置「音量+」、自定义、文本输入三个组件（0.27.0 单页包装）。 */
    private fun scheme() = LayoutScheme(
        id = 10L, name = "测试", orientation = SchemeOrientation.LANDSCAPE,
        pages = listOf(
            CanvasPage(
                touchpad = LayoutRect(0f, 0.55f, 1f, 0.45f),
                widgets = listOf(
                    Action(id = 1L, rect = LayoutRect(0.1f, 0.1f, 0.2f, 0.2f), trigger = HotkeyBinding.Preset(1)),
                    Action(id = 2L, rect = LayoutRect(0.5f, 0.1f, 0.2f, 0.2f), trigger = HotkeyBinding.Custom(CUSTOM_ID)),
                    Action(id = 3L, rect = LayoutRect(0.75f, 0.1f, 0.2f, 0.2f), trigger = null),
                ),
            ),
        ),
    )

    /** 0.27.0：替换第 0 页组件列表（其余页原样保留；测试方案均为单页）。 */
    private fun LayoutScheme.copyPage0(widgets: List<CanvasWidget>): LayoutScheme =
        copy(pages = listOf(CanvasPage(pages[0].touchpad, widgets)))

    // ---- 0.36.0 文件夹 fixtures ----

    private val FOLDER_ROOT_A = "a".repeat(32)
    private val FOLDER_ROOT_B = "b".repeat(32)

    private fun folderRoots(): List<FolderRoot> = listOf(
        FolderRoot(FOLDER_ROOT_A, true, "项目", "D:\\Project", 12),
        FolderRoot(FOLDER_ROOT_B, true, "下载", "D:\\Downloads", 3),
    )

    private fun zeroThumb() = "0".repeat(32)

    private fun folderListing(vararg entries: FolderEntry): FolderListing =
        FolderListing(entries = entries.toList(), total = entries.size)

    private fun folderFile(name: String, flags: Int = ProtocolConsts.Folder.ENTRY_FLAG_PREVIEW_TEXT) =
        FolderEntry(name, flags, 1024, 1_700_000_000, zeroThumb())

    private fun folderDir(name: String) =
        FolderEntry(name, ProtocolConsts.Folder.ENTRY_FLAG_DIR, 0, 1_700_000_000, zeroThumb())

    private fun folderScheme(
        config: FolderConfig = FolderConfig.DEFAULT,
        id: Long = 20L,
        rect: LayoutRect = LayoutRect(0.02f, 0.02f, 0.46f, 0.2f),
    ): LayoutScheme = scheme().copyPage0(listOf(Folder(id = id, rect = rect, config = config)))

    // ---- 0.42.0 磁贴板 fixtures ----

    private val TILE_BOARD_A = "00112233445566778899aabbccddeeff"
    private val TILE_BOARD_B = "ffeeddccbbaa99887766554433221100"

    private fun tileView(
        id: Int,
        row: Int = 0,
        col: Int = 0,
        spanW: Int = 1,
        spanH: Int = 1,
        label: String = "磁贴$id",
        color: Long = 0xFF0078D4L,
    ) = TileView(
        id = id,
        row = row,
        col = col,
        spanW = spanW,
        spanH = spanH,
        colorArgb = color.toInt(),
        iconId = null,
        label = label,
        liveKind = 0,
        liveStyle = 0,
        liveFlags = 0,
        liveAux = 0,
    )

    private fun tileBoards(): List<TileBoardView> = listOf(
        TileBoardView(
            id = TILE_BOARD_A,
            name = "工作",
            columns = 4,
            tiles = listOf(
                tileView(1, row = 0, col = 0, spanW = 2, label = "记事本"),
                tileView(2, row = 0, col = 2, spanH = 2, label = "资源管理器"),
                tileView(3, row = 1, col = 0, label = "计算器"),
            ),
        ),
        TileBoardView(
            id = TILE_BOARD_B,
            name = "娱乐",
            columns = 3,
            tiles = listOf(tileView(4, row = 2, col = 1, label = "音乐")),
        ),
    )

    private fun tileBoardScheme(
        boardId: String? = null,
        id: Long = 42L,
        rect: LayoutRect = LayoutRect(0.02f, 0.02f, 0.6f, 0.45f),
    ): LayoutScheme = scheme().copyPage0(
        listOf(TileBoard(id = id, rect = rect, config = TileBoardConfig(boardId))),
    )

    private val customs = listOf(CustomHotkey(CUSTOM_ID, "测试键", listOf(HotkeyStep(0, 0x41))))

    private fun setContent(
        channel: InputChannel,
        caps: Capabilities,
        editing: Boolean = false,
        drafts: CopyOnWriteArrayList<LayoutScheme>? = null,
        scheme: LayoutScheme = scheme(),
        customHotkeys: List<CustomHotkey> = customs,
        sounds: List<ResourceItem> = emptyList(),
        globalSoundVolume: Float = 1f,
        // 触发反馈（0.18.0）：单回调记录列表（音效+震动两通道一并透传）
        feedbacks: CopyOnWriteArrayList<TriggerFeedback>? = null,
        icons: List<ResourceItem> = emptyList(),
        resolveCustomIcon: ((String) -> ImageBitmap?)? = null,
        importIcons: CopyOnWriteArrayList<String>? = null,
        // 触发震动（0.17.0）：弹层装配参数（模式同音效）
        patterns: List<ResourceItem> = emptyList(),
        globalVibeIntensity: Float = 1f,
        savedVibes: CopyOnWriteArrayList<Pair<String, List<VibeSegment>>>? = null,
        // 任务栏（0.24.0）：快照/支持态/动作记录/图标解析
        taskbarItems: List<TaskbarItem> = emptyList(),
        taskbarSupported: Boolean = false,
        taskbarActions: CopyOnWriteArrayList<Pair<Long, Int>>? = null,
        resolveTaskbarIcon: ((String) -> ImageBitmap?)? = null,
        // 0.35.0 剪贴板：历史投影/粘贴进度/缩略图/动作记录
        clipboardEntries: List<ClipboardEntry> = emptyList(),
        clipboardPasting: ClipboardPasteInfo? = null,
        clipboardThumbnail: ((ClipboardEntry) -> ImageBitmap?)? = null,
        clipboardPastes: CopyOnWriteArrayList<Long>? = null,
        clipboardCopies: CopyOnWriteArrayList<Long>? = null,
        clipboardSaves: CopyOnWriteArrayList<Long>? = null,
        clipboardDeletes: CopyOnWriteArrayList<Long>? = null,
        clipboardCancels: CopyOnWriteArrayList<Boolean>? = null,
        // 0.36.0 文件夹：根快照/列表/缩略图/动作/预览
        folderRoots: List<FolderRoot> = emptyList(),
        folderSupported: Boolean = false,
        folderListings: Map<String, FolderListing> = emptyMap(),
        folderThumb: ((String) -> ImageBitmap?)? = null,
        folderPreview: FolderPreviewInfo? = null,
        folderListingRequests: CopyOnWriteArrayList<Triple<String, String, Int>>? = null,
        folderOpens: CopyOnWriteArrayList<String>? = null,
        folderReveals: CopyOnWriteArrayList<String>? = null,
        folderOpenFolders: CopyOnWriteArrayList<String>? = null,
        folderDownloads: CopyOnWriteArrayList<String>? = null,
        folderPreviewRequests: CopyOnWriteArrayList<Triple<String, String, Int>>? = null,
        // 0.42.0 磁贴板：板快照/默认板/同步态/动作/图标
        tileBoards: List<TileBoardView> = emptyList(),
        tileDefaultBoardId: String? = null,
        tileSyncing: Boolean = false,
        tileSupported: Boolean = false,
        tileActions: CopyOnWriteArrayList<Pair<String, Int>>? = null,
        resolveTileIcon: ((String) -> ImageBitmap?)? = null,
        // 0.35.0 顺带修复：自定义键长按编辑回调记录
        customEdits: CopyOnWriteArrayList<Long>? = null,
        // 0.34.0：浅色画布回归（MiTheme 提供 LocalMiDarkTheme=false，WorkspaceScreen 内部
        // MiCanvasTheme 应切到浅色色板）
        lightTheme: Boolean = false,
        // 0.34.0：注入真实 TouchpadGestureArea（截图/视觉回归用；默认假槽位保持既有 122 例）
        realTouchpad: Boolean = false,
    ) {
        composeRule.setContent {
            val content: @Composable () -> Unit = {
                Box(modifier = Modifier.fillMaxSize().testTag("root")) {
                    // 镜像 app 装配语义（SettingsStore.draftScheme 回流）：传入 drafts 时
                    // onDraftChange 的方案实时生效，编辑态交互基于最新草稿
                    var currentScheme by remember { mutableStateOf(scheme) }
                    WorkspaceScreen(
                        channel = channel,
                        caps = caps,
                        scheme = currentScheme,
                        editing = editing,
                        customHotkeys = customHotkeys,
                        touchpad = { mod ->
                            if (realTouchpad) {
                                TouchpadGestureArea(
                                    channel = channel,
                                    config = TouchpadConfig(),
                                    modifier = mod,
                                )
                            } else {
                                Box(modifier = mod.testTag(FAKE_TP_TAG))
                            }
                        },
                        // 装配端口（0.18.0）：假端口 stub（镜像 app 装配语义）
                        editor = object : SchemeEditorPort {
                            override fun onDraftChange(scheme: LayoutScheme) {
                                drafts?.add(scheme)
                                if (drafts != null) currentScheme = scheme
                            }

                            override fun save() {}
                            override fun cancel() {}
                            override fun saveAsNew(name: String) = true
                        },
                        customKeys = object : CustomKeyPort {
                            override fun edit(key: CustomHotkey) {
                                customEdits?.add(key.id)
                            }

                            override fun create() {}
                        },
                        onTriggerFeedback = { feedback -> feedbacks?.add(feedback) },
                        sound = object : SoundPort {
                            override val items get() = sounds
                            override val globalGain get() = globalSoundVolume
                            override fun preview(id: String, gain: Float?) {}
                            override fun delete(id: String) {}

                            // 测试不真导入；仅让弹层渲染导入按钮
                            override fun import(uri: android.net.Uri): String? = null
                        },
                        icon = object : IconPort {
                            override val items get() = icons
                            override fun resolve(id: String) = resolveCustomIcon?.invoke(id)
                            // 记录被删图标标识（断言回调参数用；生产侧删除行为由 IconStoreTest 覆盖）
                            override fun delete(id: String) {
                                importIcons?.add(id)
                            }

                            override fun import(uri: android.net.Uri): String? = null
                        },
                        vibe = object : VibePort {
                            override val items get() = patterns
                            override val globalGain get() = globalVibeIntensity
                            override val supportsAmplitudeControl get() = true
                            override fun preview(id: String, gain: Float?) {}
                            override fun previewDraft(segments: List<VibeSegment>, gain: Float) {}
                            override fun delete(id: String) {}

                            // 镜像 app 层 saveCustomPattern：重名避让=每次保存返回 file:<名>（测试不落盘）
                            override fun saveCustom(name: String, segments: List<VibeSegment>): String? {
                                savedVibes?.add(name to segments)
                                return "file:$name"
                            }
                        },
                        taskbar = object : TaskbarPort {
                            override val items get() = taskbarItems
                            override val supported get() = taskbarSupported
                            override fun resolveIcon(iconId: String) = resolveTaskbarIcon?.invoke(iconId)
                            override fun sendAction(id: Long, action: Int) {
                                taskbarActions?.add(id to action)
                            }
                        },
                        clipboard = object : ClipboardPort {
                            override val items get() = clipboardEntries
                            override val pasting get() = clipboardPasting
                            override fun thumbnail(entry: ClipboardEntry) = clipboardThumbnail?.invoke(entry)
                            override fun paste(id: Long) {
                                clipboardPastes?.add(id)
                            }

                            override fun cancelPaste() {
                                clipboardCancels?.add(true)
                            }
                            override fun copyTextToPhone(id: Long) {
                                clipboardCopies?.add(id)
                            }

                            override fun saveImageToGallery(id: Long) {
                                clipboardSaves?.add(id)
                            }

                            override fun delete(id: Long) {
                                clipboardDeletes?.add(id)
                            }
                        },
                        folder = object : FolderPort {
                            override val roots get() = folderRoots
                            override val supported get() = folderSupported

                            override fun listing(rootId: String, path: String): FolderListing? =
                                folderListings["$rootId\u0000$path"]

                            override fun ensureListing(
                                rootId: String,
                                path: String,
                                startIndex: Int,
                                refresh: Boolean,
                            ) {
                                folderListingRequests?.add(Triple(rootId, path, startIndex))
                            }

                            override fun resolveThumb(thumbId: String) = folderThumb?.invoke(thumbId)

                            override fun openOnPc(rootId: String, path: String) {
                                folderOpens?.add("$rootId|$path")
                            }

                            override fun revealOnPc(rootId: String, path: String) {
                                folderReveals?.add("$rootId|$path")
                            }

                            override fun openFolderOnPc(rootId: String, path: String) {
                                folderOpenFolders?.add("$rootId|$path")
                            }

                            override fun download(rootId: String, path: String) {
                                folderDownloads?.add("$rootId|$path")
                            }

                            override fun cancelDownload() {}

                            override val download get() = null

                            override fun requestPreview(rootId: String, path: String, kind: Int) {
                                folderPreviewRequests?.add(Triple(rootId, path, kind))
                            }

                            override fun cancelPreview() {}

                            override val preview get() = folderPreview
                        },
                        tile = object : TileBoardPort {
                            override val boards get() = tileBoards
                            override val defaultBoardId get() = tileDefaultBoardId
                            override val syncing get() = tileSyncing
                            override val supported get() = tileSupported
                            override fun state(boardId: String, tileId: Int): TileLiveStateView? = null
                            override fun resolveIcon(iconId: String) = resolveTileIcon?.invoke(iconId)
                            override fun sendAction(boardId: String, tileId: Int) {
                                tileActions?.add(boardId to tileId)
                            }
                        },
                    )
                }
            }
            if (lightTheme) {
                MiTheme(darkTheme = false) { content() }
            } else {
                MaterialTheme { content() }
            }
        }
    }

    @get:Rule
    val composeRule = createComposeRule()

    /**
     * 0.34.0 浅色画布：MiTheme(darkTheme=false) → WorkspaceScreen 内部 MiCanvasTheme 应
     * 提供浅色色板并渲染全部组件面（Action/旋钮/滚轮/摇杆/任务栏），无崩溃/无未解析色。
     */
    @Test
    fun lightTheme_rendersCanvasComponentFaces() {
        val lightScheme = LayoutScheme(
            id = 34L,
            name = "浅色画布",
            orientation = SchemeOrientation.LANDSCAPE,
            pages = listOf(
                CanvasPage(
                    touchpad = LayoutRect(0f, 0.62f, 1f, 0.38f),
                    widgets = listOf(
                        Action(
                            id = 1L,
                            rect = LayoutRect(0.03f, 0.03f, 0.16f, 0.18f),
                            trigger = HotkeyBinding.Preset(1),
                        ),
                        Action(
                            id = 2L,
                            rect = LayoutRect(0.03f, 0.24f, 0.16f, 0.12f),
                            trigger = null,
                        ),
                        Knob(id = 3L, rect = LayoutRect(0.22f, 0.03f, 0.18f, 0.24f)),
                        Wheel(id = 4L, rect = LayoutRect(0.44f, 0.03f, 0.08f, 0.24f)),
                        Joystick(id = 5L, rect = LayoutRect(0.56f, 0.03f, 0.18f, 0.24f)),
                        Taskbar(id = 6L, rect = LayoutRect(0.76f, 0.03f, 0.21f, 0.24f)),
                    ),
                ),
            ),
        )
        setContent(
            channel = RecordingChannel(),
            caps = CAPS_GAMEPAD_BTN.copy(taskbar = true),
            scheme = lightScheme,
            lightTheme = true,
            realTouchpad = true,
            taskbarSupported = true,
            taskbarItems = listOf(
                TaskbarItem(1L, ProtocolConsts.Taskbar.ItemState.FOREGROUND, "a".repeat(32), "记事本"),
                TaskbarItem(2L, ProtocolConsts.Taskbar.ItemState.NORMAL, "b".repeat(32), "浏览器"),
                TaskbarItem(3L, ProtocolConsts.Taskbar.ItemState.MINIMIZED, "c".repeat(32), "画图"),
                TaskbarItem(4L, ProtocolConsts.Taskbar.ItemState.PINNED_NOT_RUNNING, "d".repeat(32), "终端"),
            ),
        )
        composeRule.onNodeWithTag(WORKSPACE_CANVAS_TAG).assertExists()
        composeRule.onNodeWithTag(presetTag(1)).assertExists()
        composeRule.onNodeWithTag(knobTag(3)).assertExists()
        composeRule.onNodeWithTag(wheelTag(4)).assertExists()
        composeRule.onNodeWithTag(joystickTag(5)).assertExists()
    }

    @Test
    fun runMode_触摸板槽位按默认方案落位底部全宽() {
        setContent(RecordingChannel(), CAPS_FULL)
        val canvas = composeRule.onNodeWithTag(WORKSPACE_CANVAS_TAG).fetchSemanticsNode()
        val tp = composeRule.onNodeWithTag(FAKE_TP_TAG).fetchSemanticsNode()
        assertEquals(
            "触摸板横向覆盖全宽",
            canvas.boundsInRoot.width,
            tp.boundsInRoot.width,
            1f,
        )
        assertTrue(
            "触摸板位于画布下半部（y=0.55）",
            tp.boundsInRoot.top >= canvas.boundsInRoot.height * 0.5f,
        )
    }

    @Test
    fun runMode_点按预置按钮发送HotkeyTrigger_caps门控() {
        val channel = RecordingChannel()
        setContent(channel, CAPS_FULL)
        composeRule.onNodeWithTag(presetTag(1L)).assertIsEnabled().performClick()
        assertEquals(1, channel.events.size)
        val event = channel.events[0] as InputEvent.HotkeyTrigger
        assertEquals(1, event.presetId)
    }

    @Test
    fun runMode_点按自定义按钮发送HotkeyKeys() {
        val channel = RecordingChannel()
        setContent(channel, CAPS_FULL)
        composeRule.onNodeWithTag(customTag(CUSTOM_ID)).performClick()
        val event = channel.events[0] as InputEvent.HotkeyKeys
        assertEquals(listOf(HotkeyStep(0, 0x41)), event.steps)
    }

    @Test
    fun runMode_自定义鼠标键点按按步骤顺序发送鼠标事件() {
        val channel = RecordingChannel()
        val mouseCustoms = listOf(
            CustomHotkey(
                CUSTOM_ID, "左键+滚轮上",
                listOf(
                    HotkeyStep(0, CustomMouseKeys.LEFT),
                    HotkeyStep(0, CustomMouseKeys.WHEEL_UP),
                ),
            ),
        )
        setContent(channel, CAPS_FULL, customHotkeys = mouseCustoms)
        composeRule.onNodeWithTag(customTag(CUSTOM_ID)).performClick()
        composeRule.waitForIdle()
        assertEquals(
            listOf(
                InputEvent.PointerButton(ProtocolConsts.MouseButton.LEFT, down = true),
                InputEvent.PointerButton(ProtocolConsts.MouseButton.LEFT, down = false),
                InputEvent.PointerScroll(0, 1),
            ),
            channel.events.toList(),
        )
    }

    @Test
    fun runMode_caps缺失按钮禁用且不发事件() {
        val channel = RecordingChannel()
        setContent(channel, CAPS_NONE)
        composeRule.onNodeWithTag(presetTag(1L)).assertIsNotEnabled()
        composeRule.onNodeWithTag(customTag(CUSTOM_ID)).assertIsNotEnabled()
        composeRule.onNodeWithTag(presetTag(1L)).performClick()
        assertEquals(0, channel.events.size)
    }

    // ---------- 手柄按键（0.21.0 GAMEPAD_TAP 直传） ----------

    /** 手柄按键方案：把 fixture 的 id=1 预置键换成手柄键（默认 A）。 */
    private fun gamepadScheme(buttonId: Int = ProtocolConsts.GamepadButton.A) = scheme().copyPage0(
        scheme().pages[0].widgets.map {
            if (it.id == 1L) (it as Action).copy(trigger = HotkeyBinding.Gamepad(buttonId)) else it
        },
    )

    @Test
    fun runMode_点按手柄按钮发送GamepadTap() {
        val channel = RecordingChannel()
        setContent(channel, CAPS_FULL, scheme = gamepadScheme())
        composeRule.onNodeWithTag(gamepadTag(ProtocolConsts.GamepadButton.A.toLong()))
            .assertIsEnabled()
            .performClick()
        assertEquals(1, channel.events.size)
        val event = channel.events[0] as InputEvent.GamepadTap
        assertEquals(ProtocolConsts.GamepadButton.A, event.buttonId)
    }

    @Test
    fun runMode_caps未接手柄按钮禁用且不发事件() {
        val channel = RecordingChannel()
        setContent(channel, CAPS_NONE, scheme = gamepadScheme())
        composeRule.onNodeWithTag(gamepadTag(ProtocolConsts.GamepadButton.A.toLong())).assertIsNotEnabled()
        composeRule.onNodeWithTag(gamepadTag(ProtocolConsts.GamepadButton.A.toLong())).performClick()
        assertEquals(0, channel.events.size)
    }

    @Test
    fun runMode_旋钮绑定手柄键连发GamepadTap() {
        val channel = RecordingChannel()
        val config = KnobConfig(
            stepDegrees = 15,
            cw = HotkeyBinding.Gamepad(ProtocolConsts.GamepadButton.RT),
            ccw = HotkeyBinding.Gamepad(ProtocolConsts.GamepadButton.LT),
        )
        setContent(channel, CAPS_FULL, scheme = knobScheme(knobWidget(knob = config)))
        // 顺时针 100°（15°/格 → 6 格）→ RT ×6
        rotateGesture(startDeg = 0f, endDeg = 100f, steps = 10)
        val taps = channel.events.filterIsInstance<InputEvent.GamepadTap>()
        assertEquals(6, taps.size)
        assertTrue(taps.all { it.buttonId == ProtocolConsts.GamepadButton.RT })
    }

    @Test
    fun settings_手柄绑定serde往返与值域拒绝() {
        val binding = HotkeyBinding.Gamepad(ProtocolConsts.GamepadButton.DPAD_RIGHT)
        assertEquals(binding, WorkspaceJson.parseBinding(WorkspaceJson.writeBinding(binding)))
        // 值域外 serde 拒绝（settings v4 容错语义：畸形置 null）
        assertNull(WorkspaceJson.parseBinding(JSONObject().put(HotkeyBinding.KEY_GAMEPAD, 0x11)))
        // Action 组件多态 serde 往返
        val widget = Action(id = 5L, rect = LayoutRect(0.1f, 0.1f, 0.15f, 0.1f), trigger = binding)
        assertEquals(widget, WorkspaceJson.parseWidget(WorkspaceJson.writeWidget(widget)))
    }

    // ---------- 触发反馈（0.18.0 统一单回调；0.15.0/0.17.0 语义等价） ----------

    /** 给 PRESET(id=1) 配内置音效「叮」的方案。 */
    private fun soundScheme() = scheme().copyPage0(
        scheme().pages[0].widgets.map {
            if (it.id == 1L) (it as Action).copy(feedback = TriggerFeedback(sound = ResourceRef.Builtin("ding"))) else it
        },
    )

    @Test
    fun runMode_点按预置按钮发送后回调音效标识() {
        val channel = RecordingChannel()
        val feedbacks = CopyOnWriteArrayList<TriggerFeedback>()
        setContent(channel, CAPS_FULL, scheme = soundScheme(), feedbacks = feedbacks)
        composeRule.onNodeWithTag(presetTag(1L)).performClick()
        // 发送与反馈回调同路径：HOTKEY(0x22) 先发、反馈随后（播放侧静默兜底）
        assertEquals(1, channel.events.size)
        assertTrue(channel.events[0] is InputEvent.HotkeyTrigger)
        assertEquals(
            listOf(TriggerFeedback(sound = ResourceRef.Builtin("ding"))),
            feedbacks.toList(),
        )
    }

    @Test
    fun runMode_点按配组件音量按钮回调音量() {
        // 0.15.4：组件级音量经触发反馈透传（null=跟随全局由 app 层解析）
        val channel = RecordingChannel()
        val feedbacks = CopyOnWriteArrayList<TriggerFeedback>()
        val sounded = scheme().copyPage0(
            scheme().pages[0].widgets.map {
                if (it.id == 1L) {
                    (it as Action).copy(
                        feedback = TriggerFeedback(
                            sound = ResourceRef.Builtin("ding"),
                            soundGain = 0.4f,
                        ),
                    )
                } else {
                    it
                }
            },
        )
        setContent(channel, CAPS_FULL, scheme = sounded, feedbacks = feedbacks)
        composeRule.onNodeWithTag(presetTag(1L)).performClick()
        assertEquals(
            listOf(TriggerFeedback(sound = ResourceRef.Builtin("ding"), soundGain = 0.4f)),
            feedbacks.toList(),
        )
    }

    @Test
    fun runMode_未配反馈组件零回调() {
        val channel = RecordingChannel()
        val feedbacks = CopyOnWriteArrayList<TriggerFeedback>()
        setContent(channel, CAPS_FULL, feedbacks = feedbacks)
        composeRule.onNodeWithTag(customTag(CUSTOM_ID)).performClick()
        assertEquals(1, channel.events.size)
        assertTrue(channel.events[0] is InputEvent.HotkeyKeys)
        assertEquals(0, feedbacks.size)
    }

    @Test
    fun runMode_caps缺失灰显按钮不回调反馈() {
        val channel = RecordingChannel()
        val feedbacks = CopyOnWriteArrayList<TriggerFeedback>()
        setContent(channel, CAPS_NONE, scheme = soundScheme(), feedbacks = feedbacks)
        composeRule.onNodeWithTag(presetTag(1L)).performClick()
        assertEquals(0, channel.events.size)
        assertEquals(0, feedbacks.size)
    }

    @Test
    fun editMode_选中预置按钮_属性面板音效选用实时回写草稿() {
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        val sounds = listOf(
            ResourceItem("builtin:ding", "叮", builtin = true),
            ResourceItem("file:my.mp3", "my", builtin = false),
        )
        setContent(RecordingChannel(), CAPS_FULL, editing = true, drafts = drafts, sounds = sounds)
        // 触摸板选中（非点按组件）无属性入口
        composeRule.onNodeWithTag(FAKE_TP_TAG).performClick()
        composeRule.onNodeWithText("属性").assertDoesNotExist()
        // 选中 PRESET 组件 → 「属性」入口 → 统一属性面板 → 「音效」行内切选择 pane
        composeRule.onNodeWithTag(presetTag(1L)).performClick()
        composeRule.onNodeWithText("属性").performClick()
        composeRule.onNodeWithTag(WIDGET_PROPERTY_SHEET_TAG).assertExists()
        composeRule.onNodeWithText("音效").performClick()
        composeRule.onNodeWithTag("sound_import_btn").assertExists() // onImport 装配时导入入口可见
        // 未动音量滑杆=跟随全局（无「跟随全局」按钮）
        composeRule.onNodeWithTag("sound_follow_global_btn").assertDoesNotExist()
        // 选中即实时回写草稿（0.19.0 确认制退役，无保存按钮）
        composeRule.onNodeWithTag("sound_row_builtin:ding").performClick()
        composeRule.waitForIdle()
        val last = drafts.lastOrNull() ?: error("选用音效应产生草稿更新")
        assertEquals(ResourceRef.Builtin("ding"), (last.findWidget(1L) as Action).feedback.sound)
        assertEquals(null, (last.findWidget(1L) as Action).feedback.soundGain)
    }
    @Test
    fun editMode_属性面板调音量实时回写_跟随全局按钮回退() {
        // 0.15.4：音量滑杆拖动=自定义（Slider 经 a11y SetProgress——Material3 1.3 注入
        // drag/tap 失效，经验 #38）；「跟随全局」回退=实时回写 gain null
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        val sounds = listOf(ResourceItem("builtin:ding", "叮", builtin = true))
        setContent(
            RecordingChannel(), CAPS_FULL, editing = true, drafts = drafts,
            sounds = sounds, scheme = soundScheme(), globalSoundVolume = 0.8f,
        )
        composeRule.onNodeWithTag(presetTag(1L)).performClick()
        composeRule.onNodeWithText("属性").performClick()
        composeRule.onNodeWithText("音效").performClick()
        // 初始音量=组件未配 → 显示全局值 80%
        composeRule.onNodeWithTag("sound_volume_label").assertExists()
        composeRule.onNodeWithTag("sound_volume_slider")
            .performSemanticsAction(SemanticsActions.SetProgress) { it(0.4f) }
        composeRule.waitForIdle()
        // 拖动即实时回写（ding 已选中，gain=0.4）
        assertEquals(ResourceRef.Builtin("ding"), (drafts.last().findWidget(1L) as Action).feedback.sound)
        assertEquals("自定义音量回写", 0.4f, (drafts.last().findWidget(1L) as Action).feedback.soundGain!!, 1e-4f)

        // 返回主面板再进=初始 40%+「跟随全局」按钮可见 → 点回退=实时回写 null
        composeRule.onNodeWithText("返回").performClick()
        composeRule.onNodeWithText("音效").performClick()
        composeRule.onNodeWithTag("sound_follow_global_btn").assertExists()
        composeRule.onNodeWithTag("sound_follow_global_btn").performClick()
        composeRule.waitForIdle()
        assertEquals("回退后应跟随全局（null）", null, (drafts.last().findWidget(1L) as Action).feedback.soundGain)
    }
    @Test
    fun editMode_属性面板选无静音实时清除音效() {
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        val sounds = listOf(ResourceItem("builtin:ding", "叮", builtin = true))
        setContent(RecordingChannel(), CAPS_FULL, editing = true, drafts = drafts, sounds = sounds, scheme = soundScheme())
        composeRule.onNodeWithTag(presetTag(1L)).performClick()
        composeRule.onNodeWithText("属性").performClick()
        composeRule.onNodeWithText("音效").performClick()
        composeRule.onNodeWithTag("sound_row_none").performClick()
        composeRule.waitForIdle()
        val last = drafts.lastOrNull() ?: error("清除音效应产生草稿更新")
        assertEquals(null, (last.findWidget(1L) as Action).feedback.sound)
    }
    @Test
    fun editMode_选中旋钮属性面板出音效行() {
        // 0.15.2：音效域扩展到 knob/wheel（0.19.0 起经统一属性面板）
        setContent(RecordingChannel(), CAPS_FULL, editing = true, scheme = knobScheme(knobWidget()))
        composeRule.onNodeWithTag(knobTag(9L)).performClick()
        composeRule.onNodeWithText("属性").performClick()
        composeRule.onNodeWithText("音效").assertExists()
    }
    @Test
    fun runMode_点按预置按钮发送后回调震动标识() {
        val channel = RecordingChannel()
        val feedbacks = CopyOnWriteArrayList<TriggerFeedback>()
        setContent(channel, CAPS_FULL, scheme = vibeScheme(), feedbacks = feedbacks)
        composeRule.onNodeWithTag(presetTag(1L)).performClick()
        // 发送与反馈回调同路径：HOTKEY(0x22) 先发、震动标识随后（播放侧静默兜底）
        assertEquals(1, channel.events.size)
        assertTrue(channel.events[0] is InputEvent.HotkeyTrigger)
        assertEquals(
            listOf(TriggerFeedback(vibration = ResourceRef.Builtin("click"))),
            feedbacks.toList(),
        )
    }

    @Test
    fun runMode_音效已配震动未配_两通道独立单回调透传() {
        // 音效已配、震动未配：单回调内两通道独立——音效不为震动补位，震动不为音效补位
        val channel = RecordingChannel()
        val feedbacks = CopyOnWriteArrayList<TriggerFeedback>()
        setContent(channel, CAPS_FULL, scheme = soundScheme(), feedbacks = feedbacks)
        composeRule.onNodeWithTag(presetTag(1L)).performClick()
        assertEquals(
            listOf(TriggerFeedback(sound = ResourceRef.Builtin("ding"))),
            feedbacks.toList(),
        )
        assertTrue(feedbacks[0].vibration == null)
    }

    @Test
    fun runMode_caps缺失灰显按钮不回调震动() {
        val channel = RecordingChannel()
        val feedbacks = CopyOnWriteArrayList<TriggerFeedback>()
        setContent(channel, CAPS_NONE, scheme = vibeScheme(), feedbacks = feedbacks)
        composeRule.onNodeWithTag(presetTag(1L)).performClick()
        assertEquals(0, channel.events.size)
        assertEquals(0, feedbacks.size)
    }

    @Test
    fun runMode_旋钮旋转逐格回调震动() {
        // 0.17.0：旋钮手势震动=触发回调粒度（同 0.15.2 音效语义）——6 格连发=6 震
        val channel = RecordingChannel()
        val feedbacks = CopyOnWriteArrayList<TriggerFeedback>()
        val vibed = knobWidget().copy(
            feedback = TriggerFeedback(vibration = ResourceRef.Builtin("click"), vibeGain = 0.6f),
        )
        setContent(channel, CAPS_FULL, scheme = knobScheme(vibed), feedbacks = feedbacks)
        rotateGesture(startDeg = 0f, endDeg = 100f, steps = 10)
        assertEquals(6, channel.events.filterIsInstance<InputEvent.HotkeyTrigger>().size)
        assertEquals(6, feedbacks.size)
        assertTrue(feedbacks.all { it.vibration == ResourceRef.Builtin("click") && it.vibeGain == 0.6f })
    }

    @Test
    fun runMode_滚轮拖动回调震动() {
        val channel = RecordingChannel()
        val feedbacks = CopyOnWriteArrayList<TriggerFeedback>()
        val vibed = wheelWidget().copy(feedback = TriggerFeedback(vibration = ResourceRef.Builtin("heavy")))
        setContent(channel, CAPS_FULL, scheme = wheelScheme(vibed), feedbacks = feedbacks)
        dragWheelGesture(axisSteps = 3.5f)
        assertEquals(3, channel.events.filterIsInstance<InputEvent.HotkeyTrigger>().size)
        assertEquals(3, feedbacks.size)
        assertTrue(feedbacks.all { it.vibration == ResourceRef.Builtin("heavy") })
    }

    @Test
    fun editMode_选中预置按钮_属性面板震动选用实时回写草稿() {
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        val patterns = listOf(
            ResourceItem("builtin:click", "咔哚", builtin = true),
            ResourceItem("file:我的震动", "我的震动", builtin = false),
        )
        setContent(RecordingChannel(), CAPS_FULL, editing = true, drafts = drafts, patterns = patterns)
        // 触摸板选中（非点按组件）无属性入口；文本组件属性面板无震动行
        composeRule.onNodeWithTag(FAKE_TP_TAG).performClick()
        composeRule.onNodeWithText("属性").assertDoesNotExist()
        composeRule.onNodeWithTag(textTag()).performClick()
        composeRule.onNodeWithText("属性").performClick()
        composeRule.onNodeWithText("震动").assertDoesNotExist()
        composeRule.onNodeWithText("完成").performClick()
        // 选中 PRESET 组件 → 属性 → 震动 pane（无导入入口——震动无文件可导）
        composeRule.onNodeWithTag(presetTag(1L)).performClick()
        composeRule.onNodeWithText("属性").performClick()
        composeRule.onNodeWithTag(WIDGET_PROPERTY_SHEET_TAG).assertExists()
        composeRule.onNodeWithText("震动").performClick()
        composeRule.onNodeWithTag("vibe_new_btn").assertExists()
        composeRule.onNodeWithText("导入音频文件…").assertDoesNotExist()
        // 未动强度滑杆=跟随全局（无「跟随全局」按钮）
        composeRule.onNodeWithTag("vibe_follow_global_btn").assertDoesNotExist()
        // 选中即实时回写草稿（确认制退役）
        composeRule.onNodeWithTag("vibe_row_builtin:click").performClick()
        composeRule.waitForIdle()
        val last = drafts.lastOrNull() ?: error("选用震动应产生草稿更新")
        assertEquals(ResourceRef.Builtin("click"), (last.findWidget(1L) as Action).feedback.vibration)
        assertEquals(null, (last.findWidget(1L) as Action).feedback.vibeGain)
    }
    @Test
    fun editMode_属性面板调强度实时回写_跟随全局按钮回退() {
        // 强度滑杆拖动=自定义（Slider 经 a11y SetProgress——经验 #38）；「跟随全局」回退=实时回写 null
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        val patterns = listOf(ResourceItem("builtin:click", "咔哚", builtin = true))
        setContent(
            RecordingChannel(), CAPS_FULL, editing = true, drafts = drafts,
            patterns = patterns, scheme = vibeScheme(), globalVibeIntensity = 0.8f,
        )
        composeRule.onNodeWithTag(presetTag(1L)).performClick()
        composeRule.onNodeWithText("属性").performClick()
        composeRule.onNodeWithText("震动").performClick()
        // 初始强度=组件未配 → 显示全局值 80%
        composeRule.onNodeWithTag("vibe_intensity_label").assertExists()
        composeRule.onNodeWithTag("vibe_intensity_slider")
            .performSemanticsAction(SemanticsActions.SetProgress) { it(0.4f) }
        composeRule.waitForIdle()
        // 拖动即实时回写（click 已选中，gain=0.4）
        assertEquals(ResourceRef.Builtin("click"), (drafts.last().findWidget(1L) as Action).feedback.vibration)
        assertEquals("自定义强度回写", 0.4f, (drafts.last().findWidget(1L) as Action).feedback.vibeGain!!, 1e-4f)

        // 返回主面板再进=初始 40%+「跟随全局」按钮可见 → 点回退=实时回写 null
        composeRule.onNodeWithText("返回").performClick()
        composeRule.onNodeWithText("震动").performClick()
        composeRule.onNodeWithTag("vibe_follow_global_btn").assertExists()
        composeRule.onNodeWithTag("vibe_follow_global_btn").performClick()
        composeRule.waitForIdle()
        assertEquals("回退后应跟随全局（null）", null, (drafts.last().findWidget(1L) as Action).feedback.vibeGain)
    }
    @Test
    fun editMode_属性面板选无不震实时清除() {
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        val patterns = listOf(ResourceItem("builtin:click", "咔哚", builtin = true))
        setContent(RecordingChannel(), CAPS_FULL, editing = true, drafts = drafts, patterns = patterns, scheme = vibeScheme())
        composeRule.onNodeWithTag(presetTag(1L)).performClick()
        composeRule.onNodeWithText("属性").performClick()
        composeRule.onNodeWithText("震动").performClick()
        composeRule.onNodeWithTag("vibe_row_none").performClick()
        composeRule.waitForIdle()
        val last = drafts.lastOrNull() ?: error("清除震动应产生草稿更新")
        assertEquals(null, (last.findWidget(1L) as Action).feedback.vibration)
    }
    @Test
    fun editMode_选中旋钮属性面板出震动行() {
        // 震动域与音效一致（preset/custom/knob/wheel）
        setContent(RecordingChannel(), CAPS_FULL, editing = true, scheme = knobScheme(knobWidget()))
        composeRule.onNodeWithTag(knobTag(9L)).performClick()
        composeRule.onNodeWithText("属性").performClick()
        composeRule.onNodeWithText("震动").assertExists()
    }
    @Test
    fun editMode_属性面板新建自定义模式_编辑器保存自动选中回写草稿() {
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        val saved = CopyOnWriteArrayList<Pair<String, List<VibeSegment>>>()
        val patterns = listOf(ResourceItem("builtin:click", "咔哚", builtin = true))
        setContent(
            RecordingChannel(), CAPS_FULL, editing = true, drafts = drafts,
            patterns = patterns, savedVibes = saved,
        )
        composeRule.onNodeWithTag(presetTag(1L)).performClick()
        composeRule.onNodeWithText("属性").performClick()
        composeRule.onNodeWithTag(WIDGET_PROPERTY_SHEET_TAG).assertExists()
        composeRule.onNodeWithText("震动").performClick()
        // 列表视图 → 新建 → 编辑视图（同弹层切换，经验 #36）
        composeRule.onNodeWithTag("vibe_new_btn").performClick()
        composeRule.onNodeWithTag("vibe_editor_name").assertExists()
        // 默认 1 段（100ms@50%），保存=同步 IO 回填（镜像 app saveCustomPattern）
        composeRule.onNodeWithTag("vibe_editor_save_btn").performClick()
        composeRule.waitUntil("编辑器保存应回调 onSaveCustom", 5000) { saved.isNotEmpty() }
        composeRule.waitForIdle()
        assertEquals("自定义震动", saved[0].first)
        assertEquals(listOf(VibeSegment(100, 128)), saved[0].second)
        // 保存成功自动选中新模式（file:<名>）并实时回写草稿
        assertEquals(ResourceRef.File("自定义震动"), (drafts.last().findWidget(1L) as Action).feedback.vibration)
    }
    @Test
    fun runMode_内置图标替代文字标签_点按发送链路不变() {
        val channel = RecordingChannel()
        setContent(channel, CAPS_FULL, scheme = iconScheme())
        // 图标模式：按钮文字标签（音量+）不再渲染，组件 testTag 保留
        composeRule.onNodeWithTag(presetTag(1L)).assertExists()
        composeRule.onNodeWithText("音量+").assertDoesNotExist()
        // 发送链路零影响：HOTKEY(0x22) 照常
        composeRule.onNodeWithTag(presetTag(1L)).performClick()
        assertEquals(1, channel.events.size)
        assertTrue(channel.events[0] is InputEvent.HotkeyTrigger)
    }

    @Test
    fun runMode_无效图标标识回退文字标签() {
        val channel = RecordingChannel()
        // 内置表未知名的内置标识：类型合法、查表失败 → 渲染回退文字标签
        setContent(channel, CAPS_FULL, scheme = iconScheme(icon = ResourceRef.Builtin("nonexistent")))
        composeRule.onNodeWithText("音量+").assertExists()
    }

    @Test
    fun runMode_file图标经resolver渲染位图() {
        val channel = RecordingChannel()
        val bitmap = ImageBitmap(16, 16)
        setContent(
            channel, CAPS_FULL,
            scheme = iconScheme(icon = ResourceRef.File("icon.png")),
            // 0.18.0：resolver 收到 file 域文件名（不含前缀）
            resolveCustomIcon = { if (it == "file:icon.png") bitmap else null },
        )
        // 位图就绪：图标替代文字
        composeRule.onNodeWithText("音量+").assertDoesNotExist()
    }

    @Test
    fun runMode_resolver未就绪回退文字标签() {
        val channel = RecordingChannel()
        setContent(channel, CAPS_FULL, scheme = iconScheme(icon = ResourceRef.File("icon.png")), resolveCustomIcon = { null })
        composeRule.onNodeWithText("音量+").assertExists()
    }

    @Test
    fun editMode_选中预置按钮_属性面板图标选用实时回写草稿() {
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        val icons = BuiltinIcons.IDS.map { ResourceItem(it, it.removePrefix(BUILTIN_ICON_PREFIX), builtin = true) }
        setContent(RecordingChannel(), CAPS_FULL, editing = true, drafts = drafts, icons = icons)
        // 触摸板选中无属性入口
        composeRule.onNodeWithTag(FAKE_TP_TAG).performClick()
        composeRule.onNodeWithText("属性").assertDoesNotExist()
        // 选中 PRESET 组件 → 属性 → 图标 pane → 选内置（实时回写）
        composeRule.onNodeWithTag(presetTag(1L)).performClick()
        composeRule.onNodeWithText("属性").performClick()
        composeRule.onNodeWithTag(WIDGET_PROPERTY_SHEET_TAG).assertExists()
        composeRule.onNodeWithText("图标").performClick()
        composeRule.onNodeWithTag("icon_import_btn").assertExists() // onImport 装配时导入入口可见
        composeRule.onNodeWithTag("icon_cell_builtin:volume_up").performClick()
        composeRule.waitForIdle()
        val last = drafts.lastOrNull() ?: error("选用图标应产生草稿更新")
        assertEquals(ResourceRef.Builtin("volume_up"), (last.findWidget(1L) as Action).icon)
    }
    @Test
    fun editMode_属性面板删除已选自定义图标回落无() {
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        val deleted = CopyOnWriteArrayList<String>()
        val icons = listOf(
            ResourceItem("builtin:star", "星标", builtin = true),
            ResourceItem("file:my.png", "my", builtin = false),
        )
        // 初始=自定义图标（删除行锚定当前选中的自定义项）
        setContent(
            RecordingChannel(), CAPS_FULL, editing = true, drafts = drafts,
            icons = icons, scheme = iconScheme(icon = ResourceRef.File("my.png")), importIcons = deleted,
        )
        composeRule.onNodeWithTag(presetTag(1L)).performClick()
        composeRule.onNodeWithText("属性").performClick()
        composeRule.onNodeWithTag(WIDGET_PROPERTY_SHEET_TAG).assertExists()
        composeRule.onNodeWithText("图标").performClick()
        // 删除已选自定义图标：先回落「无」并实时回写，再回调删除（防悬挂引用）
        composeRule.onNodeWithTag("icon_delete_selected_btn").performClick()
        composeRule.waitForIdle()
        assertTrue("deleted=$deleted", deleted.contains("file:my.png"))
        composeRule.onNodeWithTag("icon_delete_selected_btn").assertDoesNotExist()
        assertEquals(null, (drafts.last().findWidget(1L) as Action).icon)
    }
    @Test
    fun editMode_属性面板选内置再选无实时清除图标() {
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        val icons = listOf(ResourceItem("builtin:star", "星标", builtin = true))
        setContent(
            RecordingChannel(), CAPS_FULL, editing = true, drafts = drafts,
            icons = icons, scheme = iconScheme(icon = ResourceRef.Builtin("volume_up")),
        )
        composeRule.onNodeWithTag(presetTag(1L)).performClick()
        composeRule.onNodeWithText("属性").performClick()
        composeRule.onNodeWithText("图标").performClick()
        composeRule.onNodeWithTag("icon_cell_builtin:star").performClick()
        composeRule.onNodeWithTag("icon_row_none").performClick()
        composeRule.waitForIdle()
        assertEquals(null, (drafts.last().findWidget(1L) as Action).icon)
    }
    @Test
    fun editMode_图标域_文本组件属性面板出图标行() {
        // 0.16.0 组件域：点按语义组件（含文本）；0.19.0 经统一属性面板
        setContent(RecordingChannel(), CAPS_FULL, editing = true, scheme = scheme()) // fixture 含 TEXT 组件
        composeRule.onNodeWithTag(textTag()).performClick()
        composeRule.onNodeWithText("属性").performClick()
        composeRule.onNodeWithText("图标").assertExists()
    }
    @Test
    fun editMode_图标域_旋钮属性面板不出图标行_音效对照在() {
        setContent(RecordingChannel(), CAPS_FULL, editing = true, scheme = knobScheme(knobWidget()))
        composeRule.onNodeWithTag(knobTag(9L)).performClick()
        composeRule.onNodeWithText("属性").performClick()
        composeRule.onNodeWithText("图标").assertDoesNotExist()
        composeRule.onNodeWithText("音效").assertExists() // 对照：音效行在
    }
    @Test
    fun editMode_拖动按钮产生草稿几何变化() {
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        setContent(RecordingChannel(), CAPS_FULL, editing = true, drafts = drafts)
        composeRule.onNodeWithTag(customTag(CUSTOM_ID)).performTouchInput {
            down(center)
            moveBy(Offset(300f, 0f))
            moveBy(Offset(300f, 0f))
            up()
        }
        composeRule.waitForIdle()
        val last = drafts.lastOrNull() ?: error("拖动应产生草稿更新")
        val moved = last.findWidget(2L) ?: error("草稿应包含被拖动组件")
        assertTrue(
            "组件 x 应向右移动（原始 0.5，实际 ${moved.rect.x}）",
            moved.rect.x > 0.5f,
        )
    }

    // ---------- 文本输入组件（0.11.0；0.11.1 实时同步） ----------

    @Test
    fun runMode_点按文本组件弹出输入层_打字实时同步() {
        val channel = RecordingChannel()
        setContent(channel, CAPS_FULL)
        composeRule
            .onNodeWithTag(textTag())
            .assertIsEnabled()
            .performClick()
        composeRule.onNodeWithTag(TEXT_INPUT_FIELD_TAG).performTextInput("hello")
        composeRule.onNodeWithTag(TEXT_INPUT_FIELD_TAG).performTextInput("123")
        // 提交即同步：两次输入各自产生 TEXT 事件（无发送按钮、弹层保持打开）
        val inserts = channel.events.filterIsInstance<InputEvent.TextInput>()
        assertEquals(listOf("hello", "123"), inserts.map { it.text })
        composeRule.onNodeWithTag(TEXT_INPUT_FIELD_TAG).assertExists()
    }

    @Test
    fun runMode_弹层内回删同步为KEY退格() {
        val channel = RecordingChannel()
        setContent(channel, CAPS_FULL)
        composeRule
            .onNodeWithTag(textTag())
            .performClick()
        val field = composeRule.onNodeWithTag(TEXT_INPUT_FIELD_TAG)
        field.performTextInput("abc")
        field.performTextClearance()
        // 清空 3 字符 → 3 码点 → KEY 退格 down/up 对（先回删后无插入）
        val backspaces = channel.events.filterIsInstance<InputEvent.KeyPress>()
            .filter { it.hidUsage == 0x2A }
        assertEquals(6, backspaces.size)
        assertTrue(backspaces[0].down)
        assertFalse(backspaces[1].down)
        assertEquals(0, channel.events.filterIsInstance<InputEvent.TextInput>()
            .count { it.text.isEmpty() })
    }

    @Test
    fun runMode_caps未开文本组件禁用且不弹层() {
        val channel = RecordingChannel()
        setContent(channel, CAPS_NONE)
        composeRule
            .onNodeWithTag(textTag())
            .assertIsNotEnabled()
            .performClick()
        composeRule.onNodeWithTag(TEXT_INPUT_FIELD_TAG).assertDoesNotExist()
        assertEquals(0, channel.events.size)
    }

    @Test
    fun editMode_picker放置文本组件_重复放置禁用() {
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        // 放置流程需要「尚未放置」的初始方案：去掉 fixture 里的文本组件
        val noTextScheme = scheme().copyPage0(scheme().pages[0].widgets.filterNot { it is Action && it.trigger == null })
        setContent(RecordingChannel(), CAPS_FULL, editing = true, drafts = drafts, scheme = noTextScheme)
        composeRule.onNodeWithText("＋ 添加组件").performClick()
        composeRule.waitForIdle()
        composeRule.onNodeWithTag(PICKER_TEXT_ROW_TAG).performScrollTo().performClick()
        composeRule.waitForIdle()
        val last = drafts.lastOrNull() ?: error("picker 放置应产生草稿更新")
        last.pages[0].widgets.filterIsInstance<Action>().firstOrNull { it.trigger == null }
            ?: error("草稿应包含文本组件")

        // 再次打开 picker：文本卡已放置且禁用
        composeRule.onNodeWithText("＋ 添加组件").performClick()
        composeRule.onNodeWithTag(PICKER_TEXT_ROW_TAG).assertIsNotEnabled()
    }

    @Test
    fun editMode_picker手柄区放置与重复放置禁用() {
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        setContent(RecordingChannel(), CAPS_FULL, editing = true, drafts = drafts)
        composeRule.onNodeWithText("＋ 添加组件").performClick()
        composeRule.waitForIdle()
        composeRule.onNodeWithTag(PICKER_GAMEPAD_CHIP_PREFIX + "A").performScrollTo().performClick()
        composeRule.waitForIdle()
        val last = drafts.lastOrNull() ?: error("手柄 chip 放置应产生草稿更新")
        last.pages[0].widgets.filterIsInstance<Action>().firstOrNull { it.trigger is HotkeyBinding.Gamepad }
            ?: error("草稿应包含手柄按键组件")

        // 再次打开 picker：A 键已放置且禁用
        composeRule.onNodeWithText("＋ 添加组件").performClick()
        composeRule.onNodeWithTag(PICKER_GAMEPAD_CHIP_PREFIX + "A").assertIsNotEnabled()
    }

    @Test
    fun editMode_picker_caps未接手柄区降级提示() {
        setContent(RecordingChannel(), CAPS_FULL.copy(gamepad = false), editing = true)
        composeRule.onNodeWithText("＋ 添加组件").performClick()
        composeRule.waitForIdle()
        composeRule
            .onNodeWithText("PC 端虚拟手柄不可用（未安装 ViGEmBus 驱动）——安装驱动并重连后启用")
            .assertExists()
        composeRule.onNodeWithTag(PICKER_GAMEPAD_CHIP_PREFIX + "A").assertDoesNotExist()
    }
    @Test
    fun runMode_旋钮顺时针旋转按灵敏度连发绑定键() {
        val channel = RecordingChannel()
        setContent(channel, CAPS_FULL, scheme = knobScheme(knobWidget()))
        composeRule.onNodeWithTag(knobTag(9L)).assertIsEnabled()
        // 顺时针 100°（15°/格 → 6 格，10° 浮点余量防 flaky）→ 音量+ ×6
        rotateGesture(startDeg = 0f, endDeg = 100f, steps = 10)
        val triggers = channel.events.filterIsInstance<InputEvent.HotkeyTrigger>()
        assertEquals(6, triggers.size)
        assertTrue(triggers.all { it.presetId == 1 })
    }

    @Test
    fun runMode_旋钮逆时针触发反向绑定键() {
        val channel = RecordingChannel()
        setContent(channel, CAPS_FULL, scheme = knobScheme(knobWidget()))
        // 逆时针 100° → 音量− ×6
        rotateGesture(startDeg = 100f, endDeg = 0f, steps = 10)
        val triggers = channel.events.filterIsInstance<InputEvent.HotkeyTrigger>()
        assertEquals(6, triggers.size)
        assertTrue(triggers.all { it.presetId == 2 })
    }

    @Test
    fun runMode_单事件大跳一次算清多格() {
        val channel = RecordingChannel()
        setContent(channel, CAPS_FULL, scheme = knobScheme(knobWidget()))
        // 单次 move 事件跨 100°（分段=1）：多格连发一次算清
        rotateGesture(startDeg = 0f, endDeg = 100f, steps = 1)
        val triggers = channel.events.filterIsInstance<InputEvent.HotkeyTrigger>()
        assertEquals(6, triggers.size)
    }

    @Test
    fun runMode_手抬起重置段内弧度() {
        val channel = RecordingChannel()
        setContent(channel, CAPS_FULL, scheme = knobScheme(knobWidget()))
        // 两次手势各 28°（各触发 1 格）：若段内弧度未重置则 56° 累计=3 格
        rotateGesture(startDeg = 0f, endDeg = 28f, steps = 4)
        rotateGesture(startDeg = 0f, endDeg = 28f, steps = 4)
        val triggers = channel.events.filterIsInstance<InputEvent.HotkeyTrigger>()
        assertEquals("抬手后余量应丢弃（两次各 1 格）", 2, triggers.size)
    }

    @Test
    fun runMode_旋钮旋转逐格播音效() {
        // 0.15.2：旋钮手势音效=触发回调粒度（每过一格回调一次）——慢转棘轮逐格一声；
        // 6 格连发=6 声，与触发节奏 1:1（SoundPool maxStreams=4 天然限流防重叠爆音）
        val channel = RecordingChannel()
        val feedbacks = CopyOnWriteArrayList<TriggerFeedback>()
        val sounded = knobWidget().copy(feedback = TriggerFeedback(sound = ResourceRef.Builtin("ding")))
        setContent(channel, CAPS_FULL, scheme = knobScheme(sounded), feedbacks = feedbacks)
        rotateGesture(startDeg = 0f, endDeg = 100f, steps = 10)
        assertEquals(6, channel.events.filterIsInstance<InputEvent.HotkeyTrigger>().size)
        assertEquals(6, feedbacks.size)
        assertTrue(feedbacks.all { it.sound == ResourceRef.Builtin("ding") })
    }

    @Test
    fun runMode_旋钮单事件大跳音效合并一声() {
        // 快速甩动=单 move 事件跨 100°，onRotate 一次回调 triggers=6 → 发 6 格+播 1 声（自适应防刷屏）
        val channel = RecordingChannel()
        val feedbacks = CopyOnWriteArrayList<TriggerFeedback>()
        val sounded = knobWidget().copy(feedback = TriggerFeedback(sound = ResourceRef.Builtin("ding")))
        setContent(channel, CAPS_FULL, scheme = knobScheme(sounded), feedbacks = feedbacks)
        rotateGesture(startDeg = 0f, endDeg = 100f, steps = 1)
        assertEquals(6, channel.events.filterIsInstance<InputEvent.HotkeyTrigger>().size)
        assertEquals("单事件大跳合并一声", 1, feedbacks.size)
    }

    @Test
    fun runMode_caps缺失旋钮禁用且旋转不触发() {
        val channel = RecordingChannel()
        setContent(channel, CAPS_NONE, scheme = knobScheme(knobWidget()))
        composeRule.onNodeWithTag(knobTag(9L)).assertIsNotEnabled()
        rotateGesture(startDeg = 0f, endDeg = 100f, steps = 10)
        assertEquals(0, channel.events.size)
    }

    @Test
    fun runMode_无绑定旋钮禁用不触发() {
        val channel = RecordingChannel()
        val unbound = KnobConfig(stepDegrees = 15, cw = null, ccw = null)
        setContent(channel, CAPS_FULL, scheme = knobScheme(knobWidget(knob = unbound)))
        composeRule.onNodeWithTag(knobTag(9L)).assertIsNotEnabled()
        rotateGesture(startDeg = 0f, endDeg = 100f, steps = 10)
        assertEquals(0, channel.events.size)
    }

    @Test
    fun editMode_拖动旋钮产生草稿几何变化() {
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        val channel = RecordingChannel()
        setContent(channel, CAPS_FULL, editing = true, drafts = drafts, scheme = knobScheme(knobWidget()))
        composeRule.onNodeWithTag(knobTag(9L)).performTouchInput {
            down(center)
            moveBy(Offset(300f, 0f))
            moveBy(Offset(300f, 0f))
            up()
        }
        composeRule.waitForIdle()
        val last = drafts.lastOrNull() ?: error("拖动应产生草稿更新")
        val moved = last.findWidget(9L) ?: error("草稿应包含被拖动旋钮")
        assertTrue("旋钮 x 应向右移动（原始 0.4，实际 ${moved.rect.x}）", moved.rect.x > 0.4f)
        // 编辑态无旋转手势：拖动不发键
        assertTrue(channel.events.isEmpty())
    }

    @Test
    fun editMode_picker放置旋钮_默认配置落位并自动弹属性面板() {
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        setContent(RecordingChannel(), CAPS_FULL, editing = true, drafts = drafts)
        composeRule.onNodeWithText("＋ 添加组件").performClick()
        composeRule.waitForIdle()
        composeRule.onNodeWithTag(PICKER_KNOB_ROW_TAG).performScrollTo().performClick()
        composeRule.waitForIdle()
        // 先放置后配置（0.19.0）：picker 关闭、属性面板自动打开（预填默认值）
        composeRule.onNodeWithTag(KNOB_STEP_SLIDER_TAG).assertExists()
        composeRule.waitForIdle()
        val last = drafts.lastOrNull() ?: error("放置应产生草稿更新")
        val knob = last.pages[0].widgets.filterIsInstance<Knob>().firstOrNull() ?: error("草稿应包含旋钮组件")
        assertEquals(KnobConfig.DEFAULT, knob.config)
        assertTrue("新组件 id 恒为正（方案内唯一）", knob.id > 0L)
        // 智能落位：不与触摸板（y≥0.55）重叠
        assertTrue("旋钮应落在触摸板之上", knob.rect.y + knob.rect.h <= 0.55f + 1e-3f)
    }
    @Test
    fun editMode_属性面板改旋钮灵敏度与换绑() {
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        setContent(RecordingChannel(), CAPS_FULL, editing = true, drafts = drafts, scheme = knobScheme(knobWidget()))
        // 选中旋钮 → 属性面板
        composeRule.onNodeWithTag(knobTag(9L)).performClick()
        composeRule.onNodeWithText("属性").performClick()
        composeRule.waitForIdle()
        // 灵敏度拉满 → 90°/步（经无障碍 SetProgress 动作：Material3 1.3 Slider 对
        // 测试注入的 drag/tap 均不响应，a11y 与 TalkBack 调节走同一 onValueChange 链路）
        composeRule.onNodeWithTag(KNOB_STEP_SLIDER_TAG)
            .performSemanticsAction(SemanticsActions.SetProgress) { it(KnobConfig.STEP_MAX_DEGREES.toFloat()) }
        composeRule.waitForIdle()
        // 顺时针换绑为「静音」（preset 3），选中即回主面板
        composeRule.onNodeWithTag(KNOB_CW_ROW_TAG).performClick()
        composeRule.waitForIdle()
        composeRule.onNodeWithText("静音").performClick()
        composeRule.waitForIdle()
        // 实时回写：无确认按钮，改动逐项落草稿
        val last = drafts.lastOrNull() ?: error("属性面板改动应产生草稿更新")
        val knob = (last.findWidget(9L) as Knob).config
        assertEquals(KnobConfig.STEP_MAX_DEGREES, knob.stepDegrees)
        assertEquals(HotkeyBinding.Preset(0x0003), knob.cw)
        assertEquals(HotkeyBinding.Preset(0x0002), knob.ccw)
    }

    @Test
    fun editMode_属性面板旋钮换绑手柄键() {
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        setContent(RecordingChannel(), CAPS_FULL, editing = true, drafts = drafts, scheme = knobScheme(knobWidget()))
        // 选中旋钮 → 属性面板 → 顺时针行换绑
        composeRule.onNodeWithTag(knobTag(9L)).performClick()
        composeRule.onNodeWithText("属性").performClick()
        composeRule.waitForIdle()
        composeRule.onNodeWithTag(KNOB_CW_ROW_TAG).performClick()
        composeRule.waitForIdle()
        // 选键面板手柄区：点「RT」（PickerRow 精确匹配；手柄区在 560dp 限高滚动列底部，
        // 需先滚入视口再点击——经验 #49 底部内容被裁剪）
        composeRule.onNodeWithText("RT").performScrollTo().performClick()
        composeRule.waitForIdle()
        val last = drafts.lastOrNull() ?: error("换绑手柄键应产生草稿更新")
        assertEquals(
            HotkeyBinding.Gamepad(ProtocolConsts.GamepadButton.RT),
            (last.findWidget(9L) as Knob).config.cw,
        )
    }
    @Test
    fun runMode_纵向滚轮上滑按灵敏度连发绑定键() {
        val channel = RecordingChannel()
        setContent(channel, CAPS_FULL, scheme = wheelScheme(wheelWidget()))
        composeRule.onNodeWithTag(wheelTag(11L)).assertIsEnabled()
        // 上滑 3.5 格（32dp/格，0.5 格余量防 flaky）→ 音量+ ×3
        dragWheelGesture(axisSteps = 3.5f)
        val triggers = channel.events.filterIsInstance<InputEvent.HotkeyTrigger>()
        assertEquals(3, triggers.size)
        assertTrue(triggers.all { it.presetId == 1 })
    }

    @Test
    fun runMode_滚轮拖动逐格播音效() {
        // 0.15.2：滚轮手势音效=触发回调粒度——3 格连发=3 声（同旋钮棘轮语义）
        val channel = RecordingChannel()
        val feedbacks = CopyOnWriteArrayList<TriggerFeedback>()
        val sounded = wheelWidget().copy(feedback = TriggerFeedback(sound = ResourceRef.Builtin("pop")))
        setContent(channel, CAPS_FULL, scheme = wheelScheme(sounded), feedbacks = feedbacks)
        dragWheelGesture(axisSteps = 3.5f)
        assertEquals(3, channel.events.filterIsInstance<InputEvent.HotkeyTrigger>().size)
        assertEquals(3, feedbacks.size)
        assertTrue(feedbacks.all { it.sound == ResourceRef.Builtin("pop") })
    }

    @Test
    fun runMode_纵向滚轮下滑触发反向绑定键() {
        val channel = RecordingChannel()
        setContent(channel, CAPS_FULL, scheme = wheelScheme(wheelWidget()))
        // 下滑 3.5 格 → 音量− ×3
        dragWheelGesture(axisSteps = -3.5f)
        val triggers = channel.events.filterIsInstance<InputEvent.HotkeyTrigger>()
        assertEquals(3, triggers.size)
        assertTrue(triggers.all { it.presetId == 2 })
    }

    @Test
    fun runMode_横向滚轮左右滑动触发对应绑定键() {
        val channel = RecordingChannel()
        val horizontal = WheelConfig(orientation = WheelOrientation.HORIZONTAL)
        setContent(channel, CAPS_FULL, scheme = wheelScheme(wheelWidget(wheel = horizontal)))
        // 左滑 2.5 格 → 音量+ ×2；右滑 2.5 格 → 音量− ×2
        dragWheelGesture(axisSteps = 2.5f, vertical = false)
        dragWheelGesture(axisSteps = -2.5f, vertical = false)
        val triggers = channel.events.filterIsInstance<InputEvent.HotkeyTrigger>()
        assertEquals(4, triggers.size)
        assertEquals(2, triggers.count { it.presetId == 1 })
        assertEquals(2, triggers.count { it.presetId == 2 })
    }

    @Test
    fun runMode_滚轮单事件大位移一次算清多格() {
        val channel = RecordingChannel()
        setContent(channel, CAPS_FULL, scheme = wheelScheme(wheelWidget()))
        // 单次 move 事件跨 5.5 格：多格连发一次算清
        dragWheelGesture(axisSteps = 5.5f, chunks = 1)
        val triggers = channel.events.filterIsInstance<InputEvent.HotkeyTrigger>()
        assertEquals(5, triggers.size)
    }

    @Test
    fun runMode_滚轮手抬起重置段内余量() {
        val channel = RecordingChannel()
        setContent(channel, CAPS_FULL, scheme = wheelScheme(wheelWidget()))
        // 两次手势各 1.4 格（各触发 1 格）：若段内距离未重置则累计 2.8 格=2 格 → 共 2 次
        dragWheelGesture(axisSteps = 1.4f)
        dragWheelGesture(axisSteps = 1.4f)
        val triggers = channel.events.filterIsInstance<InputEvent.HotkeyTrigger>()
        assertEquals("抬手后余量应丢弃（两次各 1 格）", 2, triggers.size)
    }

    @Test
    fun runMode_caps缺失滚轮禁用且拖动不触发() {
        val channel = RecordingChannel()
        setContent(channel, CAPS_NONE, scheme = wheelScheme(wheelWidget()))
        composeRule.onNodeWithTag(wheelTag(11L)).assertIsNotEnabled()
        dragWheelGesture(axisSteps = 3.5f)
        assertEquals(0, channel.events.size)
    }

    @Test
    fun runMode_无绑定滚轮禁用不触发() {
        val channel = RecordingChannel()
        val unbound = WheelConfig(positive = null, negative = null)
        setContent(channel, CAPS_FULL, scheme = wheelScheme(wheelWidget(wheel = unbound)))
        composeRule.onNodeWithTag(wheelTag(11L)).assertIsNotEnabled()
        dragWheelGesture(axisSteps = 3.5f)
        assertEquals(0, channel.events.size)
    }

    @Test
    fun editMode_拖动滚轮产生草稿几何变化() {
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        val channel = RecordingChannel()
        setContent(channel, CAPS_FULL, editing = true, drafts = drafts, scheme = wheelScheme(wheelWidget()))
        composeRule.onNodeWithTag(wheelTag(11L)).performTouchInput {
            down(center)
            moveBy(Offset(300f, 0f))
            moveBy(Offset(300f, 0f))
            up()
        }
        composeRule.waitForIdle()
        val last = drafts.lastOrNull() ?: error("拖动应产生草稿更新")
        val moved = last.findWidget(11L) ?: error("草稿应包含被拖动滚轮")
        assertTrue("滚轮 x 应向右移动（原始 0.4，实际 ${moved.rect.x}）", moved.rect.x > 0.4f)
        // 编辑态无滚动手势：拖动不发键
        assertTrue(channel.events.isEmpty())
    }

    @Test
    fun editMode_picker放置滚轮_默认配置落位并自动弹属性面板() {
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        setContent(RecordingChannel(), CAPS_FULL, editing = true, drafts = drafts)
        composeRule.onNodeWithText("＋ 添加组件").performClick()
        composeRule.waitForIdle()
        composeRule.onNodeWithTag(PICKER_WHEEL_ROW_TAG).performScrollTo().performClick()
        composeRule.waitForIdle()
        // 先放置后配置：属性面板自动打开（默认预绑定音量+/-、32dp/格纵向）
        composeRule.onNodeWithTag(WHEEL_STEP_SLIDER_TAG).assertExists()
        composeRule.waitForIdle()
        val last = drafts.lastOrNull() ?: error("放置应产生草稿更新")
        val wheel = last.pages[0].widgets.filterIsInstance<Wheel>().firstOrNull() ?: error("草稿应包含滚轮组件")
        assertEquals(WheelConfig.DEFAULT, wheel.config)
        assertTrue("新组件 id 恒为正（方案内唯一）", wheel.id > 0L)
    }
    @Test
    fun editMode_属性面板改滚轮灵敏度换绑与切横向() {
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        setContent(RecordingChannel(), CAPS_FULL, editing = true, drafts = drafts, scheme = wheelScheme(wheelWidget()))
        // 选中滚轮 → 属性面板
        composeRule.onNodeWithTag(wheelTag(11L)).performClick()
        composeRule.onNodeWithText("属性").performClick()
        composeRule.waitForIdle()
        // 灵敏度拉满 → 96dp/格（同旋钮：Slider 走 a11y SetProgress）
        composeRule.onNodeWithTag(WHEEL_STEP_SLIDER_TAG)
            .performSemanticsAction(SemanticsActions.SetProgress) { it(WheelConfig.STEP_MAX_DP.toFloat()) }
        composeRule.waitForIdle()
        // 切横向（两向绑定保留，行标签变向左/向右）
        composeRule.onNodeWithTag(WHEEL_ORIENTATION_HORIZONTAL_TAG).performClick()
        composeRule.waitForIdle()
        // 正方向（向左）换绑为「静音」（preset 3），实时回写
        composeRule.onNodeWithTag(WHEEL_POSITIVE_ROW_TAG).performClick()
        composeRule.waitForIdle()
        composeRule.onNodeWithText("静音").performClick()
        composeRule.waitForIdle()
        val last = drafts.lastOrNull() ?: error("属性面板改动应产生草稿更新")
        val wheel = (last.findWidget(11L) as Wheel).config
        assertEquals(WheelConfig.STEP_MAX_DP, wheel.stepDp)
        assertEquals(WheelOrientation.HORIZONTAL, wheel.orientation)
        assertEquals(HotkeyBinding.Preset(0x0003), wheel.positive)
        assertEquals("切朝向保留负向绑定", HotkeyBinding.Preset(0x0002), wheel.negative)
    }
    @Test
    fun runMode_摇杆推上方按住W_抬手抬起() {
        val channel = RecordingChannel()
        setContent(channel, CAPS_FULL, scheme = joystickScheme(joystickWidget()))
        composeRule.onNodeWithTag(joystickTag(13L)).assertIsEnabled()
        pushJoystick(dx = 0f, dy = -0.4f)
        // 按住式语义：down W → up W（无点按/HOTKEY 事件）
        val keys = keyPresses(channel)
        assertEquals(listOf(0x1A to true, 0x1A to false), keys.map { it.hidUsage to it.down })
        assertTrue(channel.events.all { it is InputEvent.KeyPress })
    }

    @Test
    fun runMode_摇杆斜向组合相邻两键() {
        val channel = RecordingChannel()
        setContent(channel, CAPS_FULL, scheme = joystickScheme(joystickWidget()))
        // 推右上（NE）= 按住 W+D，抬手两键抬起（先纵后横顺序稳定）
        pushJoystick(dx = 0.283f, dy = -0.283f)
        val keys = keyPresses(channel)
        assertEquals(
            listOf(0x1A to true, 0x07 to true, 0x1A to false, 0x07 to false),
            keys.map { it.hidUsage to it.down },
        )
    }

    @Test
    fun runMode_摇杆方位切换_旧键抬起新键按下() {
        val channel = RecordingChannel()
        setContent(channel, CAPS_FULL, scheme = joystickScheme(joystickWidget()))
        composeRule.onNodeWithTag(joystickTag(13L)).performTouchInput {
            val r = minOf(width, height)
            down(center)
            moveBy(Offset(0f, -r * 0.4f))                     // 推上方 → W down
            moveTo(Offset(center.x + r * 0.4f, center.y))     // 单事件直推右方（跨 NE 不经停）→ W up + D down
            up()                                              // 抬手 → D up
        }
        composeRule.waitForIdle()
        val keys = keyPresses(channel)
        assertEquals(
            listOf(0x1A to true, 0x1A to false, 0x07 to true, 0x07 to false),
            keys.map { it.hidUsage to it.down },
        )
    }

    @Test
    fun runMode_死区内按下不触发_推出死区才触发() {
        val channel = RecordingChannel()
        setContent(channel, CAPS_FULL, scheme = joystickScheme(joystickWidget()))
        // 死区=短边半宽×25%；推入 0.1×宽 < 0.125×短边 → 不触发
        pushJoystick(dx = 0.1f, dy = 0f)
        assertEquals("死区内推入不应产生任何事件", 0, channel.events.size)
        // 推出死区（0.4×短边）→ 触发
        pushJoystick(dx = 0f, dy = -0.4f)
        val keys = keyPresses(channel)
        assertEquals(listOf(0x1A to true, 0x1A to false), keys.map { it.hidUsage to it.down })
    }

    @Test
    fun runMode_中心键按住语义() {
        val channel = RecordingChannel()
        val withCenter = JoystickConfig(center = HeldBinding.Key(0x2C)) // 中心=空格，方向仍 W/A/S/D
        setContent(channel, CAPS_FULL, scheme = joystickScheme(joystickWidget(joystick = withCenter)))
        // 原地按下+抬手（不推出死区）→ 中心键按住/抬起
        pushJoystick(dx = 0f, dy = 0f)
        val keys = keyPresses(channel)
        assertEquals(listOf(0x2C to true, 0x2C to false), keys.map { it.hidUsage to it.down })
    }

    @Test
    fun runMode_摇杆无caps门控_仅看绑定有效性() {
        val channel = RecordingChannel()
        // KEY(0x20) 是协议 v1 核心能力：CAPS_NONE 下摇杆仍可用（与旋钮/滚轮的差异点）
        setContent(channel, CAPS_NONE, scheme = joystickScheme(joystickWidget()))
        composeRule.onNodeWithTag(joystickTag(13L)).assertIsEnabled()
        pushJoystick(dx = 0f, dy = -0.4f)
        assertEquals(2, keyPresses(channel).size)
    }

    @Test
    fun runMode_全空绑定摇杆禁用不触发() {
        val channel = RecordingChannel()
        val unbound = JoystickConfig(up = null, down = null, left = null, right = null, center = null)
        setContent(channel, CAPS_FULL, scheme = joystickScheme(joystickWidget(joystick = unbound)))
        composeRule.onNodeWithTag(joystickTag(13L)).assertIsNotEnabled()
        pushJoystick(dx = 0f, dy = -0.4f)
        assertEquals(0, channel.events.size)
    }

    // ---------- 摇杆×手柄键按住式（0.22.0 GAMEPAD_BTN，HeldBinding 绑定域） ----------

    @Test
    fun runMode_摇杆推上手柄A按住GAMEPAD_BTN_抬手抬起() {
        val channel = RecordingChannel()
        val config = JoystickConfig(up = HeldBinding.Gamepad(ProtocolConsts.GamepadButton.A))
        setContent(channel, CAPS_GAMEPAD_BTN, scheme = joystickScheme(joystickWidget(joystick = config)))
        composeRule.onNodeWithTag(joystickTag(13L)).assertIsEnabled()
        pushJoystick(dx = 0f, dy = -0.4f)
        // 按住式语义：down A → up A（无 TAP/KEY 事件）
        val btns = channel.events.filterIsInstance<InputEvent.GamepadBtn>()
        assertEquals(
            listOf(
                ProtocolConsts.GamepadButton.A to true,
                ProtocolConsts.GamepadButton.A to false,
            ),
            btns.map { it.buttonId to it.down },
        )
        assertTrue(channel.events.all { it is InputEvent.GamepadBtn })
    }

    @Test
    fun runMode_摇杆斜向混绑_手柄键与单键组合先纵后横() {
        val channel = RecordingChannel()
        val config = JoystickConfig(
            up = HeldBinding.Gamepad(ProtocolConsts.GamepadButton.A),
            left = HeldBinding.Key(0x04),
            down = null,
            right = null,
        )
        setContent(channel, CAPS_GAMEPAD_BTN, scheme = joystickScheme(joystickWidget(joystick = config)))
        // 推左上（NW）= 纵(手柄A) + 横(W)：down 按先纵后横，抬手按 prev 集序逆序释放
        pushJoystick(dx = -0.283f, dy = -0.283f)
        assertEquals(
            listOf(
                InputEvent.GamepadBtn(ProtocolConsts.GamepadButton.A, down = true),
                InputEvent.KeyPress(0x04, down = true, mods = 0),
                InputEvent.GamepadBtn(ProtocolConsts.GamepadButton.A, down = false),
                InputEvent.KeyPress(0x04, down = false, mods = 0),
            ),
            channel.events,
        )
    }

    @Test
    fun runMode_摇杆仅手柄键caps缺位禁用不触发() {
        val channel = RecordingChannel()
        val config = JoystickConfig(
            up = HeldBinding.Gamepad(ProtocolConsts.GamepadButton.A),
            down = null,
            left = null,
            right = null,
        )
        // CAPS_FULL 有 bit6 无 bit7：按住式手柄键不可用（0.21.0 PC 配对场景）
        setContent(channel, CAPS_FULL, scheme = joystickScheme(joystickWidget(joystick = config)))
        composeRule.onNodeWithTag(joystickTag(13L)).assertIsNotEnabled()
        pushJoystick(dx = 0f, dy = -0.4f)
        assertEquals(0, channel.events.size)
    }

    @Test
    fun runMode_摇杆手柄键缺位但单键有效_手柄路径被过滤() {
        val channel = RecordingChannel()
        val config = JoystickConfig(
            up = HeldBinding.Gamepad(ProtocolConsts.GamepadButton.A),
            left = HeldBinding.Key(0x04),
            down = null,
            right = null,
        )
        setContent(channel, CAPS_FULL, scheme = joystickScheme(joystickWidget(joystick = config)))
        composeRule.onNodeWithTag(joystickTag(13L)).assertIsEnabled() // 左=W 单键可用
        pushJoystick(dx = 0f, dy = -0.4f)
        // 推上=手柄 A 槽：目标集被 caps 过滤零发送（运行态双守卫，UI 灰显之外的最后防线）
        assertEquals(0, channel.events.size)
        // 推左=W 单键槽：照常 down/up
        pushJoystick(dx = -0.4f, dy = 0f)
        assertEquals(
            listOf(
                InputEvent.KeyPress(0x04, down = true, mods = 0),
                InputEvent.KeyPress(0x04, down = false, mods = 0),
            ),
            channel.events,
        )
    }

    @Test
    fun settings_摇杆绑定serde_旧int兼容与新对象往返() {
        // 新对象形式往返（单键+手柄键混合，未绑定为 0）
        val config = JoystickConfig(
            up = HeldBinding.Gamepad(ProtocolConsts.GamepadButton.A),
            down = HeldBinding.Key(0x16),
            left = null,
            right = null,
            center = HeldBinding.Gamepad(ProtocolConsts.GamepadButton.LS),
        )
        val widget = Joystick(id = 7L, rect = LayoutRect(0.1f, 0.1f, 0.2f, 0.2f), config = config)
        assertEquals(widget, WorkspaceJson.parseWidget(WorkspaceJson.writeWidget(widget)))
        // 旧版 int 形式兼容读取（0.21.0 及更早 settings 升级不重置）
        val legacy = WorkspaceJson.parseWidget(
            JSONObject()
                .put("type", "joystick")
                .put("id", 7L)
                .put("shape", "pill")
                .put("rect", WorkspaceJson.writeRect(LayoutRect(0.1f, 0.1f, 0.2f, 0.2f)))
                .put(
                    "config",
                    JSONObject()
                        .put("deadZone", 25)
                        .put("up", 0x1A)
                        .put("down", 0x16)
                        .put("left", 0x04)
                        .put("right", 0)
                        .put("center", 0),
                ),
        ) as Joystick
        assertEquals(HeldBinding.Key(0x1A), legacy.config.up)
        assertEquals(HeldBinding.Key(0x16), legacy.config.down)
        assertEquals(HeldBinding.Key(0x04), legacy.config.left)
        assertNull(legacy.config.right)
        assertNull(legacy.config.center)
        // 畸形绑定置空不丢组件（{"key":目录外} / {"gamepad":越界} / 未知域对象）
        val malformed = WorkspaceJson.parseWidget(
            JSONObject()
                .put("type", "joystick")
                .put("id", 8L)
                .put("shape", "pill")
                .put("rect", WorkspaceJson.writeRect(LayoutRect(0.1f, 0.1f, 0.2f, 0.2f)))
                .put(
                    "config",
                    JSONObject()
                        .put("deadZone", 25)
                        .put("up", JSONObject().put(HeldBinding.KEY_KEY, 0x99))
                        .put("down", JSONObject().put(HeldBinding.KEY_GAMEPAD, 0x11))
                        .put("left", JSONObject().put(HotkeyBinding.KEY_PRESET, 1))
                        .put("right", 0)
                        .put("center", 0),
                ),
        ) as Joystick
        assertNull(malformed.config.up)
        assertNull(malformed.config.down)
        assertNull(malformed.config.left)
    }

    @Test
    fun editMode_属性面板摇杆换绑手柄键() {
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        setContent(RecordingChannel(), CAPS_GAMEPAD_BTN, editing = true, drafts = drafts, scheme = joystickScheme(joystickWidget()))
        composeRule.onNodeWithTag(joystickTag(13L)).performClick()
        composeRule.onNodeWithText("属性").performClick()
        composeRule.waitForIdle()
        composeRule.onNodeWithTag(JOYSTICK_UP_ROW_TAG).performClick()
        composeRule.waitForIdle()
        // 手柄区在限高滚动列底部（经验 #49）：先滚动到 A chip 再点选
        composeRule.onNodeWithTag(JOYSTICK_PICK_GAMEPAD_CHIP_PREFIX + ProtocolConsts.GamepadButton.A)
            .performScrollTo()
            .performClick()
        composeRule.waitForIdle()
        val last = drafts.lastOrNull() ?: error("属性面板改动应产生草稿更新")
        assertEquals(
            HeldBinding.Gamepad(ProtocolConsts.GamepadButton.A),
            (last.findWidget(13L) as Joystick).config.up,
        )
    }

    @Test
    fun editMode_摇杆选键面板caps缺手柄区降级() {
        setContent(RecordingChannel(), CAPS_FULL, editing = true, scheme = joystickScheme(joystickWidget()))
        composeRule.onNodeWithTag(joystickTag(13L)).performClick()
        composeRule.onNodeWithText("属性").performClick()
        composeRule.waitForIdle()
        composeRule.onNodeWithTag(JOYSTICK_UP_ROW_TAG).performClick()
        composeRule.waitForIdle()
        // 无 bit7：降级文案可见、手柄 chip 不存在
        composeRule.onNodeWithText("PC 端虚拟手柄不可用（未安装 ViGEmBus 驱动）——安装驱动并重连后启用")
            .performScrollTo()
            .assertExists()
        composeRule.onNodeWithTag(JOYSTICK_PICK_GAMEPAD_CHIP_PREFIX + ProtocolConsts.GamepadButton.A)
            .assertDoesNotExist()
    }

    // ---------- 摇杆轴模式（0.23.0 GAMEPAD_AXIS 状态帧，与按键模式互斥） ----------

    @Test
    fun runMode_轴模式推上发GamepadAxis_抬手回中零() {
        val channel = RecordingChannel()
        val config = JoystickConfig(output = JoystickOutput.GAMEPAD_AXIS)
        val caps = CAPS_GAMEPAD_BTN.copy(gamepadAxis = true)
        setContent(channel, caps, scheme = joystickScheme(joystickWidget(joystick = config)))
        composeRule.onNodeWithTag(joystickTag(13L)).assertIsEnabled()
        pushJoystick(dx = 0f, dy = -0.4f)
        val axes = channel.events.filterIsInstance<InputEvent.GamepadAxis>()
        assertTrue("应有轴帧", axes.isNotEmpty())
        assertTrue("按住位应有上推帧 y>0（-dy 对齐 XInput）", axes.dropLast(1).any { it.y > 0 })
        assertEquals("抬手恒发回中 (0,0)", 0 to 0, axes.last().x to axes.last().y)
        assertTrue(channel.events.all { it is InputEvent.GamepadAxis })
    }

    @Test
    fun runMode_轴模式死区内恒零() {
        val channel = RecordingChannel()
        val config = JoystickConfig(output = JoystickOutput.GAMEPAD_AXIS)
        val caps = CAPS_GAMEPAD_BTN.copy(gamepadAxis = true)
        setContent(channel, caps, scheme = joystickScheme(joystickWidget(joystick = config)))
        pushJoystick(dx = 0.1f, dy = 0f)
        val axes = channel.events.filterIsInstance<InputEvent.GamepadAxis>()
        assertTrue(axes.isNotEmpty())
        assertTrue("死区内所有轴帧应为 (0,0)", axes.all { it.x == 0 && it.y == 0 })
    }

    @Test
    fun runMode_轴模式斜推_分量符号正确() {
        val channel = RecordingChannel()
        val config = JoystickConfig(output = JoystickOutput.GAMEPAD_AXIS)
        val caps = CAPS_GAMEPAD_BTN.copy(gamepadAxis = true)
        setContent(channel, caps, scheme = joystickScheme(joystickWidget(joystick = config)))
        pushJoystick(dx = 0.283f, dy = -0.283f)
        val axes = channel.events.filterIsInstance<InputEvent.GamepadAxis>()
        assertTrue("右上推（按住位）：x>0 且 y>0", axes.dropLast(1).any { it.x > 0 && it.y > 0 })
    }

    @Test
    fun runMode_轴模式caps缺位禁用不触发() {
        val channel = RecordingChannel()
        val config = JoystickConfig(output = JoystickOutput.GAMEPAD_AXIS)
        // CAPS_GAMEPAD_BTN 无 bit8：轴模式不可用（0.22.0 PC 配对场景）
        setContent(channel, CAPS_GAMEPAD_BTN, scheme = joystickScheme(joystickWidget(joystick = config)))
        composeRule.onNodeWithTag(joystickTag(13L)).assertIsNotEnabled()
        pushJoystick(dx = 0f, dy = -0.4f)
        assertEquals(0, channel.events.size)
    }

    @Test
    fun settings_摇杆outputSerde往返与缺失回退() {
        // 新格式往返（轴模式）
        val widget = Joystick(id = 9L, rect = LayoutRect(0.1f, 0.1f, 0.2f, 0.2f), config = JoystickConfig(output = JoystickOutput.GAMEPAD_AXIS))
        assertEquals(widget, WorkspaceJson.parseWidget(WorkspaceJson.writeWidget(widget)))
        // 缺失 output（0.22.0 及更早 settings）→ 回退按键模式
        val legacy = WorkspaceJson.parseWidget(
            JSONObject()
                .put("type", "joystick")
                .put("id", 9L)
                .put("shape", "pill")
                .put("rect", WorkspaceJson.writeRect(LayoutRect(0.1f, 0.1f, 0.2f, 0.2f)))
                .put(
                    "config",
                    JSONObject()
                        .put("deadZone", 25)
                        .put("up", 0x1A)
                        .put("down", 0x16)
                        .put("left", 0x04)
                        .put("right", 0x07)
                        .put("center", 0),
                ),
        ) as Joystick
        assertEquals(JoystickOutput.KEYS, legacy.config.output)
        assertEquals(HeldBinding.Key(0x1A), legacy.config.up)
        // 非法 output → 回退
        val bogus = WorkspaceJson.parseWidget(
            JSONObject(WorkspaceJson.writeWidget(widget).toString().replace("\"gamepadAxis\"", "\"bogus\"")),
        ) as Joystick
        assertEquals(JoystickOutput.KEYS, bogus.config.output)
    }

    @Test
    fun editMode_属性面板切轴模式_绑定行隐藏与回切() {
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        val caps = CAPS_GAMEPAD_BTN.copy(gamepadAxis = true)
        setContent(RecordingChannel(), caps, editing = true, drafts = drafts, scheme = joystickScheme(joystickWidget()))
        composeRule.onNodeWithTag(joystickTag(13L)).performClick()
        composeRule.onNodeWithText("属性").performClick()
        composeRule.waitForIdle()
        // 切轴模式：草稿 output 变更 + 五绑定行隐藏（互斥语义）
        composeRule.onNodeWithTag(JOYSTICK_OUTPUT_AXIS_CHIP_TAG).performClick()
        composeRule.waitForIdle()
        val axisDraft = (drafts.lastOrNull()?.findWidget(13L) as Joystick).config
        assertEquals(JoystickOutput.GAMEPAD_AXIS, axisDraft.output)
        composeRule.onNodeWithTag(JOYSTICK_UP_ROW_TAG).assertDoesNotExist()
        // 切回按键模式：绑定行回归
        composeRule.onNodeWithTag(JOYSTICK_OUTPUT_KEYS_CHIP_TAG).performClick()
        composeRule.waitForIdle()
        val keysDraft = (drafts.lastOrNull()?.findWidget(13L) as Joystick).config
        assertEquals(JoystickOutput.KEYS, keysDraft.output)
        composeRule.onNodeWithTag(JOYSTICK_UP_ROW_TAG).assertExists()
    }

    @Test
    fun editMode_属性面板轴chip缺位禁用() {
        // 无 bit8：轴 chip 禁用 + 降级文案
        setContent(RecordingChannel(), CAPS_GAMEPAD_BTN, editing = true, scheme = joystickScheme(joystickWidget()))
        composeRule.onNodeWithTag(joystickTag(13L)).performClick()
        composeRule.onNodeWithText("属性").performClick()
        composeRule.waitForIdle()
        composeRule.onNodeWithTag(JOYSTICK_OUTPUT_AXIS_CHIP_TAG).assertIsNotEnabled()
        composeRule.onNodeWithText("PC 端虚拟手柄不可用（未安装 ViGEmBus 驱动）——安装驱动并重连后启用")
            .assertExists()
    }

    @Test
    fun editMode_拖动摇杆产生草稿几何变化() {
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        val channel = RecordingChannel()
        setContent(channel, CAPS_FULL, editing = true, drafts = drafts, scheme = joystickScheme(joystickWidget()))
        composeRule.onNodeWithTag(joystickTag(13L)).performTouchInput {
            down(center)
            moveBy(Offset(300f, 0f))
            moveBy(Offset(300f, 0f))
            up()
        }
        composeRule.waitForIdle()
        val last = drafts.lastOrNull() ?: error("拖动应产生草稿更新")
        val moved = last.findWidget(13L) ?: error("草稿应包含被拖动摇杆")
        assertTrue("摇杆 x 应向右移动（原始 0.4，实际 ${moved.rect.x}）", moved.rect.x > 0.4f)
        // 编辑态无摇杆手势：拖动不发键
        assertTrue(channel.events.isEmpty())
    }

    @Test
    fun editMode_picker放置摇杆_默认配置落位并自动弹属性面板() {
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        setContent(RecordingChannel(), CAPS_FULL, editing = true, drafts = drafts)
        composeRule.onNodeWithText("＋ 添加组件").performClick()
        composeRule.waitForIdle()
        composeRule.onNodeWithTag(PICKER_JOYSTICK_ROW_TAG).performScrollTo().performClick()
        composeRule.waitForIdle()
        // 先放置后配置：属性面板自动打开（默认预绑定 WASD、死区 25%）
        composeRule.onNodeWithTag(JOYSTICK_DEADZONE_SLIDER_TAG).assertExists()
        composeRule.waitForIdle()
        val last = drafts.lastOrNull() ?: error("放置应产生草稿更新")
        val joystick = last.pages[0].widgets.filterIsInstance<Joystick>().firstOrNull() ?: error("草稿应包含摇杆组件")
        assertEquals(JoystickConfig.DEFAULT, joystick.config)
        assertTrue("新组件 id 恒为正（方案内唯一）", joystick.id > 0L)
    }
    @Test
    fun editMode_属性面板改摇杆死区与换绑() {
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        setContent(RecordingChannel(), CAPS_FULL, editing = true, drafts = drafts, scheme = joystickScheme(joystickWidget()))
        // 选中摇杆 → 属性面板
        composeRule.onNodeWithTag(joystickTag(13L)).performClick()
        composeRule.onNodeWithText("属性").performClick()
        composeRule.waitForIdle()
        // 死区拉满 → 50%（同旋钮：Slider 走 a11y SetProgress）
        composeRule.onNodeWithTag(JOYSTICK_DEADZONE_SLIDER_TAG)
            .performSemanticsAction(SemanticsActions.SetProgress) { it(JoystickConfig.DEAD_ZONE_MAX_PERCENT.toFloat()) }
        composeRule.waitForIdle()
        // 「上」换绑为 K（单键目录字母分组 FilterChip，实时回主面板）
        composeRule.onNodeWithTag(JOYSTICK_UP_ROW_TAG).performClick()
        composeRule.waitForIdle()
        composeRule.onNodeWithText("K").performClick()
        composeRule.waitForIdle()
        val last = drafts.lastOrNull() ?: error("属性面板改动应产生草稿更新")
        val joystick = (last.findWidget(13L) as Joystick).config
        assertEquals(JoystickConfig.DEAD_ZONE_MAX_PERCENT, joystick.deadZonePercent)
        assertEquals("K 的 HID usage=0x0E（A=0x04 起算，非 ASCII 码）", HeldBinding.Key(0x0E), joystick.up)
        assertEquals("其余向保留出厂绑定", HeldBinding.Key(JoystickConfig.DEFAULT_DOWN), joystick.down)
        assertEquals(HeldBinding.Key(JoystickConfig.DEFAULT_LEFT), joystick.left)
        assertEquals(HeldBinding.Key(JoystickConfig.DEFAULT_RIGHT), joystick.right)
    }

    /** 给 PRESET(id=1) 配内置震动「咔哒」的方案。 */
    private fun vibeScheme() = scheme().copyPage0(
        scheme().pages[0].widgets.map {
            if (it.id == 1L) (it as Action).copy(feedback = TriggerFeedback(vibration = ResourceRef.Builtin("click"))) else it
        },
    )

    /** 给 PRESET(id=1) 配内置图标「音量+」的方案。 */
    private fun iconScheme(icon: ResourceRef? = ResourceRef.Builtin("volume_up")) = scheme().copyPage0(
        scheme().pages[0].widgets.map { if (it.id == 1L) (it as Action).copy(icon = icon) else it },
    )

    private fun knobWidget(id: Long = 9L, knob: KnobConfig = KnobConfig.DEFAULT, x: Float = 0.4f, y: Float = 0.35f) =
        Knob(id = id, rect = LayoutRect(x, y, 0.2f, 0.2f), config = knob)

    private fun knobScheme(knob: Knob) = scheme().copyPage0(listOf(knob))

    /** 沿圆弧注入旋转手势：从 [startDeg] 到 [endDeg]（屏幕坐标，正角=顺时针）分 [steps] 段。 */
    private fun rotateGesture(startDeg: Float, endDeg: Float, steps: Int) {
        composeRule.onNodeWithTag(knobTag(9L)).performTouchInput {
            val r = minOf(center.x, center.y) * 0.4f
            fun pos(deg: Float) = Offset(
                center.x + r * kotlin.math.cos(deg * kotlin.math.PI.toFloat() / 180f),
                center.y + r * kotlin.math.sin(deg * kotlin.math.PI.toFloat() / 180f),
            )
            down(pos(startDeg))
            for (i in 1..steps) {
                val frac = i.toFloat() / steps
                moveTo(pos(startDeg + (endDeg - startDeg) * frac))
            }
            up()
        }
        composeRule.waitForIdle()
    }

    private fun wheelWidget(
        id: Long = 11L,
        wheel: WheelConfig = WheelConfig.DEFAULT,
        x: Float = 0.4f,
        y: Float = 0.05f,
        w: Float = 0.1f,
        h: Float = 0.4f,
    ) = Wheel(id = id, rect = LayoutRect(x, y, w, h), config = wheel)

    private fun wheelScheme(wheel: Wheel) = scheme().copyPage0(listOf(wheel))

    /**
     * 沿轴向注入拖动手势：[axisSteps] 为格数（带符号：正=正方向[纵向上/横左]、负=负方向），
     * 分 [chunks] 段 move（chunks=1 即单事件大位移）。
     */
    private fun dragWheelGesture(
        axisSteps: Float,
        stepDp: Int = WheelConfig.DEFAULT_STEP_DP,
        vertical: Boolean = true,
        chunks: Int = 6,
    ) {
        composeRule.onNodeWithTag(wheelTag(11L)).performTouchInput {
            val stepPx = with(density) { stepDp.dp.toPx() }
            down(center)
            repeat(chunks) {
                val delta = axisSteps * stepPx / chunks
                moveBy(if (vertical) Offset(0f, -delta) else Offset(-delta, 0f))
            }
            up()
        }
        composeRule.waitForIdle()
    }

    private fun joystickWidget(
        id: Long = 13L,
        joystick: JoystickConfig = JoystickConfig.DEFAULT,
        x: Float = 0.4f,
        y: Float = 0.05f,
    ) = Joystick(id = id, rect = LayoutRect(x, y, 0.2f, 0.2f), config = joystick)

    private fun joystickScheme(widget: Joystick) = scheme().copyPage0(listOf(widget))

    /** 过滤出 KEY 事件（摇杆按住语义的载体）。 */
    private fun keyPresses(channel: RecordingChannel) = channel.events.filterIsInstance<InputEvent.KeyPress>()

    /** 推动摇杆：down 中心 → 沿 [dx,dy]（短边比例）推到 0.4×短边半径（必越过 25% 死区）→ 抬手。 */
    private fun pushJoystick(id: Long = 13L, dx: Float, dy: Float) {
        composeRule.onNodeWithTag(joystickTag(id)).performTouchInput {
            val r = minOf(width, height)
            down(center)
            moveBy(Offset(r * dx, r * dy))
            up()
        }
        composeRule.waitForIdle()
    }

    // ---------- 统一属性面板：换绑/形状（0.19.0 新增） ----------

    @Test
    fun editMode_属性面板换绑按键与形状() {
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        setContent(RecordingChannel(), CAPS_FULL, editing = true, drafts = drafts)
        composeRule.onNodeWithTag(presetTag(1L)).performClick()
        composeRule.onNodeWithText("属性").performClick()
        // 换绑：按键行 → 选键 pane（placedKeys 排除自身）→ 静音（选中即回主面板）
        composeRule.onNodeWithText("按键").performClick()
        composeRule.waitForIdle()
        composeRule.onNodeWithText("静音").performClick()
        composeRule.waitForIdle()
        // 形状：胶囊 → 方角（实时回写）
        composeRule.onNodeWithText("方角").performClick()
        composeRule.waitForIdle()
        val last = drafts.lastOrNull() ?: error("属性面板改动应产生草稿更新")
        val action = last.findWidget(1L) as Action
        assertEquals(HotkeyBinding.Preset(0x0003), action.trigger)
        assertEquals(ButtonShape.RECT, action.shape)
    }

    @Test
    fun editMode_picker组件数达上限全禁用() {
        // 27 个预置组件占满 → picker 全区禁用（防 normalize 静默截断）
        val full = (1..WorkspaceGeometry.MAX_WIDGETS_PER_PAGE).map { i ->
            Action(
                id = i.toLong(),
                rect = LayoutRect(0f, 0f, 0.1f, 0.1f),
                trigger = HotkeyBinding.Preset(((i - 1) % 11) + 1),
            )
        }
        setContent(RecordingChannel(), CAPS_FULL, editing = true, scheme = scheme().copyPage0(full))
        composeRule.onNodeWithText("＋ 添加组件").performClick()
        composeRule.waitForIdle()
        composeRule.onNodeWithTag(PICKER_TEXT_ROW_TAG).assertIsNotEnabled()
        composeRule.onNodeWithTag(PICKER_KNOB_ROW_TAG).assertIsNotEnabled()
        composeRule.onNodeWithTag(PICKER_WHEEL_ROW_TAG).assertIsNotEnabled()
        composeRule.onNodeWithTag(PICKER_JOYSTICK_ROW_TAG).assertIsNotEnabled()
    }

    // ---------- 缩放手柄（0.19.0 直接操纵尺寸，滑杆行退役） ----------

    @Test
    fun editMode_缩放手柄拖拽改宽高_左上角锚定() {
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        setContent(RecordingChannel(), CAPS_FULL, editing = true, drafts = drafts)
        composeRule.onNodeWithTag(customTag(CUSTOM_ID)).performClick()
        composeRule.onNodeWithTag(RESIZE_HANDLE_TAG).performTouchInput {
            down(center)
            moveBy(Offset(150f, 100f))
            up()
        }
        composeRule.waitForIdle()
        val last = drafts.lastOrNull() ?: error("手柄拖拽应产生草稿更新")
        val resized = last.findWidget(2L) ?: error("草稿应包含被调整组件")
        assertTrue("宽应增大（原始 0.2，实际 ${resized.rect.w}）", resized.rect.w > 0.2f)
        assertTrue("高应增大（原始 0.2，实际 ${resized.rect.h}）", resized.rect.h > 0.2f)
        assertEquals("左上角锚定", 0.5f, resized.rect.x, 1e-3f)
        assertEquals("左上角锚定", 0.1f, resized.rect.y, 1e-3f)
    }

    @Test
    fun editMode_触摸板缩放手柄改宽() {
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        setContent(RecordingChannel(), CAPS_FULL, editing = true, drafts = drafts)
        composeRule.onNodeWithTag(FAKE_TP_TAG).performClick()
        composeRule.onNodeWithTag(RESIZE_HANDLE_TAG).performTouchInput {
            down(center)
            moveBy(Offset(-150f, 0f))
            up()
        }
        composeRule.waitForIdle()
        val last = drafts.lastOrNull() ?: error("手柄拖拽应产生草稿更新")
        val tp = last.pages[0].touchpad ?: error("触摸板应存在")
        assertTrue("触摸板宽应缩小（原始 1.0，实际 ${tp.w}）", tp.w < 1f)
    }

    @Test
    fun editMode_选中触摸板可删除_删除后槽位消失组件保留() {
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        setContent(RecordingChannel(), CAPS_FULL, editing = true, drafts = drafts)
        composeRule.onNodeWithTag(FAKE_TP_TAG).performClick()
        composeRule.waitForIdle()
        // 触摸板选中：删除出现（可移除）、属性仍不出现（属性仅画布组件）
        composeRule.onNodeWithText("删除").assertExists()
        composeRule.onNodeWithText("属性").assertDoesNotExist()
        composeRule.onNodeWithText("删除").performClick()
        composeRule.waitForIdle()
        val last = drafts.lastOrNull() ?: error("删除触摸板应产生草稿更新")
        assertNull("删除后该页无触摸板", last.pages[0].touchpad)
        assertEquals("组件不受影响", 3, last.pages[0].widgets.size)
        composeRule.onNodeWithTag(FAKE_TP_TAG).assertDoesNotExist()
    }

    @Test
    fun editMode_触摸板移除后从picker恢复() {
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        val withoutTouchpad = scheme().copy(
            pages = listOf(CanvasPage(touchpad = null, widgets = scheme().pages[0].widgets)),
        )
        setContent(
            RecordingChannel(),
            CAPS_FULL,
            editing = true,
            drafts = drafts,
            scheme = withoutTouchpad,
        )
        composeRule.onNodeWithTag(FAKE_TP_TAG).assertDoesNotExist()
        composeRule.onNodeWithText("＋ 添加组件").performClick()
        composeRule.waitForIdle()
        composeRule.onNodeWithTag(PICKER_TOUCHPAD_ROW_TAG).performScrollTo().assertIsEnabled().performClick()
        composeRule.waitForIdle()
        val last = drafts.lastOrNull() ?: error("恢复触摸板应产生草稿更新")
        assertEquals(
            "恢复默认底部全宽（按方案朝向）",
            DefaultSchemes.defaultTouchpadRect(last.orientation),
            last.pages[0].touchpad,
        )
        composeRule.onNodeWithTag(FAKE_TP_TAG).assertExists()
        // 恢复后再次打开 picker：卡片灰显「已放置」
        composeRule.onNodeWithText("＋ 添加组件").performClick()
        composeRule.waitForIdle()
        composeRule.onNodeWithTag(PICKER_TOUCHPAD_ROW_TAG).performScrollTo().assertIsNotEnabled()
    }

    @Test
    fun editMode_picker触摸板已放置时灰显() {
        setContent(RecordingChannel(), CAPS_FULL, editing = true)
        composeRule.onNodeWithText("＋ 添加组件").performClick()
        composeRule.waitForIdle()
        composeRule.onNodeWithTag(PICKER_TOUCHPAD_ROW_TAG).performScrollTo().assertIsNotEnabled()
    }

    @Test
    fun editMode_缩放手柄切换选中后跟随新组件() {
        // 0.19.1 回归：pointerInput 协程跨重组存活、key 不随选中切换变化——onResize 闭包
        // 若不经 rememberUpdatedState 读最新值，切换选中后手柄视觉跟过去了、拖拽仍改旧组件
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        setContent(RecordingChannel(), CAPS_FULL, editing = true, drafts = drafts)
        // 第一步：选中预置组件（0.1,0.1,0.2,0.2）拖手柄放大
        composeRule.onNodeWithTag(presetTag(1L)).performClick()
        composeRule.onNodeWithTag(RESIZE_HANDLE_TAG).performTouchInput {
            down(center)
            moveBy(Offset(150f, 100f))
            up()
        }
        composeRule.waitForIdle()
        val firstPresetW = drafts.last().findWidget(1L)!!.rect.w
        assertTrue("第一步：预置组件应被放大（w=$firstPresetW）", firstPresetW > 0.2f)
        // 第二步：切换到自定义组件（0.5,0.1,0.2,0.2）再拖手柄 → 应改新组件，旧组件不再变化
        composeRule.onNodeWithTag(customTag(CUSTOM_ID)).performClick()
        composeRule.onNodeWithTag(RESIZE_HANDLE_TAG).performTouchInput {
            down(center)
            moveBy(Offset(150f, 100f))
            up()
        }
        composeRule.waitForIdle()
        val last = drafts.last()
        val custom = last.findWidget(2L) ?: error("草稿应包含自定义组件")
        assertTrue(
            "切换后手柄应作用于新选中组件（custom w=${custom.rect.w} h=${custom.rect.h}）",
            custom.rect.w > 0.2f && custom.rect.h > 0.2f,
        )
        assertEquals(
            "旧组件不应被再次缩放",
            firstPresetW,
            last.findWidget(1L)!!.rect.w,
            1e-3f,
        )
    }

    // ---------- 任务栏组件（0.24.0 TASKBAR_* 双端） ----------

    /** 任务栏组件 fixture（默认方案尾部追加，避开触摸板区域）。 */
    private fun taskbarWidget(
        id: Long = 20L,
        x: Float = 0.3f,
        y: Float = 0.35f,
        config: TaskbarConfig = TaskbarConfig.DEFAULT,
    ) = Taskbar(id = id, rect = LayoutRect(x, y, 0.4f, 0.12f), config = config)

    private fun taskbarScheme(t: Taskbar) = scheme().copyPage0(scheme().pages[0].widgets + t)

    /** 任务栏 testTag 镜像（widgetTag 运行时生成同值）。 */
    private fun taskbarTag(id: Long) = "workspace_btn_taskbar_$id"

    /** 快照 fixture：前台记事本 + 最小化浏览器 + 固定未运行画图。 */
    private fun taskbarItems() = listOf(
        TaskbarItem(0x10204L, ProtocolConsts.Taskbar.ItemState.FOREGROUND, "61".repeat(16), "记事本"),
        TaskbarItem(0x10205L, ProtocolConsts.Taskbar.ItemState.MINIMIZED, "62".repeat(16), "浏览器"),
        TaskbarItem(0x1122334455667788L, ProtocolConsts.Taskbar.ItemState.PINNED_NOT_RUNNING, "63".repeat(16), "画图"),
    )

    @Test
    fun settings_任务栏serde往返与畸形拒绝() {
        val widget = Taskbar(id = 7L, rect = LayoutRect(0.2f, 0.3f, 0.5f, 0.12f), shape = ButtonShape.RECT)
        assertEquals(widget, WorkspaceJson.parseWidget(WorkspaceJson.writeWidget(widget)))
        // 未知 type 静默跳过（旧 APK 读新 settings 的兼容语义，0.11.0 先例）
        assertNull(
            WorkspaceJson.parseWidget(
                JSONObject("""{"type":"future_thing","id":9,"rect":{"x":0.1,"y":0.1,"w":0.1,"h":0.1}}""")
            ),
        )
        // 缺 id / 缺 rect 拒绝
        assertNull(WorkspaceJson.parseWidget(JSONObject("""{"type":"taskbar","id":9}""")))
    }

    @Test
    fun taskbar_每方案至多一个_dedupKey哨兵归并() {
        val s = taskbarScheme(taskbarWidget(20L))
            .copyPage0(taskbarScheme(taskbarWidget(20L)).pages[0].widgets + taskbarWidget(21L, x = 0.1f))
        val normalized = WorkspaceGeometry.normalizeScheme(s)
        assertEquals(
            "两个任务栏组件按 dedupKey 归并为一个",
            1,
            normalized.pages[0].widgets.filterIsInstance<Taskbar>().size,
        )
    }

    @Test
    fun runMode_任务栏渲染快照_点按发送ACTIVATE() {
        val channel = RecordingChannel()
        val actions = CopyOnWriteArrayList<Pair<Long, Int>>()
        setContent(
            channel, CAPS_FULL.copy(taskbar = true),
            scheme = taskbarScheme(taskbarWidget()),
            taskbarItems = taskbarItems(), taskbarSupported = true, taskbarActions = actions,
        )
        composeRule.onNodeWithTag(TASKBAR_ITEM_TAG_PREFIX + "0").assertExists().performClick()
        assertEquals(
            listOf(0x10204L to ProtocolConsts.Taskbar.Action.ACTIVATE),
            actions.toList(),
        )
    }

    @Test
    fun runMode_任务栏点按固定未运行项发送LAUNCH() {
        val channel = RecordingChannel()
        val actions = CopyOnWriteArrayList<Pair<Long, Int>>()
        setContent(
            channel, CAPS_FULL.copy(taskbar = true),
            scheme = taskbarScheme(taskbarWidget()),
            taskbarItems = taskbarItems(), taskbarSupported = true, taskbarActions = actions,
        )
        composeRule.onNodeWithTag(TASKBAR_ITEM_TAG_PREFIX + "2").performClick()
        assertEquals(
            listOf(0x1122334455667788L to ProtocolConsts.Taskbar.Action.LAUNCH),
            actions.toList(),
        )
    }

    @Test
    fun runMode_任务栏长按弹关闭确认_确认后发送CLOSE() {
        val channel = RecordingChannel()
        val actions = CopyOnWriteArrayList<Pair<Long, Int>>()
        setContent(
            channel, CAPS_FULL.copy(taskbar = true),
            scheme = taskbarScheme(taskbarWidget()),
            taskbarItems = taskbarItems(), taskbarSupported = true, taskbarActions = actions,
        )
        composeRule.onNodeWithTag(TASKBAR_ITEM_TAG_PREFIX + "0").performTouchInput { longClick() }
        composeRule.waitForIdle()
        // 确认弹层显示窗口标题（0.24.0 用户决策：先弹确认再关闭）
        composeRule.onNodeWithText("确定关闭「记事本」吗？").assertExists()
        composeRule.onNodeWithTag(TASKBAR_CLOSE_CONFIRM_TAG).performClick()
        composeRule.waitForIdle()
        assertEquals(
            listOf(0x10204L to ProtocolConsts.Taskbar.Action.CLOSE),
            actions.toList(),
        )
    }

    @Test
    fun runMode_任务栏长按取消不发送() {
        val channel = RecordingChannel()
        val actions = CopyOnWriteArrayList<Pair<Long, Int>>()
        setContent(
            channel, CAPS_FULL.copy(taskbar = true),
            scheme = taskbarScheme(taskbarWidget()),
            taskbarItems = taskbarItems(), taskbarSupported = true, taskbarActions = actions,
        )
        composeRule.onNodeWithTag(TASKBAR_ITEM_TAG_PREFIX + "0").performTouchInput { longClick() }
        composeRule.waitForIdle()
        composeRule.onNodeWithText("取消").performClick()
        composeRule.waitForIdle()
        assertEquals("取消关闭不应发送动作", emptyList<Pair<Long, Int>>(), actions.toList())
    }

    @Test
    fun runMode_caps缺失任务栏灰显提示不发事件() {
        val channel = RecordingChannel()
        val actions = CopyOnWriteArrayList<Pair<Long, Int>>()
        setContent(
            channel, CAPS_FULL, // taskbar=false（PC 未置 bit9）
            scheme = taskbarScheme(taskbarWidget()),
            taskbarItems = taskbarItems(), taskbarSupported = false, taskbarActions = actions,
        )
        composeRule.onNodeWithTag(taskbarTag(20L)).assertExists()
        composeRule.onNodeWithText("PC 不支持").assertExists()
        composeRule.onNodeWithTag(TASKBAR_ITEM_TAG_PREFIX + "0").assertDoesNotExist()
    }

    @Test
    fun runMode_断线未连接提示() {
        // supported=false（断线）但 caps.taskbar=true：组件灰显「未连接」
        setContent(
            RecordingChannel(), CAPS_FULL.copy(taskbar = true),
            scheme = taskbarScheme(taskbarWidget()),
            taskbarItems = emptyList(), taskbarSupported = false,
        )
        composeRule.onNodeWithText("未连接").assertExists()
    }

    @Test
    fun editMode_picker放置任务栏_自动弹属性面板且二次放置灰显() {
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        setContent(RecordingChannel(), CAPS_FULL.copy(taskbar = true), editing = true, drafts = drafts)
        composeRule.onNodeWithText("＋ 添加组件").performClick()
        composeRule.waitForIdle()
        composeRule.onNodeWithTag(PICKER_TASKBAR_ROW_TAG).performScrollTo().performClick()
        composeRule.waitForIdle()
        val last = drafts.lastOrNull() ?: error("放置应产生草稿更新")
        val taskbar = last.pages[0].widgets.filterIsInstance<Taskbar>().firstOrNull() ?: error("草稿应包含任务栏组件")
        assertTrue("新组件 id 恒为正", taskbar.id > 0L)
        // 再开 picker：已放置 → 任务栏行灰显（dedupKey 哨兵）
        composeRule.onNodeWithText("＋ 添加组件").performClick()
        composeRule.waitForIdle()
        composeRule.onNodeWithTag(PICKER_TASKBAR_ROW_TAG).performScrollTo().assertIsNotEnabled()
    }

    @Test
    fun editMode_picker任务栏行_caps不支持灰显() {
        setContent(RecordingChannel(), CAPS_FULL, editing = true) // taskbar=false
        composeRule.onNodeWithText("＋ 添加组件").performClick()
        composeRule.waitForIdle()
        composeRule.onNodeWithTag(PICKER_TASKBAR_ROW_TAG).performScrollTo().assertIsNotEnabled()
    }

    // ---------- 任务栏 0.25.0：图标大小/网格换行/同应用堆叠 ----------

    private val iconA = "a".repeat(32)
    private val iconB = "b".repeat(32)
    private val iconC = "c".repeat(32)

    /** 堆叠 fixture：A 应用三窗口（同 iconId，PC z 序）+ B 应用一窗口 + 固定未运行项 C。 */
    private fun stackedItems() = listOf(
        TaskbarItem(0x201L, ProtocolConsts.Taskbar.ItemState.FOREGROUND, iconA, "A 窗口一"),
        TaskbarItem(0x202L, ProtocolConsts.Taskbar.ItemState.NORMAL, iconB, "B 窗口"),
        TaskbarItem(0x203L, ProtocolConsts.Taskbar.ItemState.MINIMIZED, iconA, "A 窗口二"),
        TaskbarItem(0x204L, ProtocolConsts.Taskbar.ItemState.MINIMIZED, iconA, "A 窗口三"),
        TaskbarItem(0x205L, ProtocolConsts.Taskbar.ItemState.PINNED_NOT_RUNNING, iconC, "C 固定项"),
    )

    /** 网格 fixture：12 个互不相同 iconId 的后台窗口（每条目独立组）。 */
    private fun gridItems() = (0 until 12).map { i ->
        TaskbarItem(0x300L + i, ProtocolConsts.Taskbar.ItemState.NORMAL, String.format("%032x", i), "窗 $i")
    }

    @Test
    fun runMode_堆叠同应用窗口合并一格计数角标() {
        setContent(
            RecordingChannel(), CAPS_FULL.copy(taskbar = true),
            scheme = taskbarScheme(taskbarWidget()),
            taskbarItems = stackedItems(), taskbarSupported = true,
        )
        // 5 条目归并为 3 组（A 堆叠+计数角标）；平铺第 4 格不存在
        composeRule.onNodeWithTag(TASKBAR_ITEM_TAG_PREFIX + "2").assertExists()
        composeRule.onNodeWithTag(TASKBAR_ITEM_TAG_PREFIX + "3").assertDoesNotExist()
        // 角标在 combinedClickable 合并语义边界内，testTag 仅 unmerged 树可见
        composeRule.onNodeWithTag(TASKBAR_BADGE_TAG_PREFIX + "0", useUnmergedTree = true).assertExists()
        composeRule.onNodeWithTag(TASKBAR_BADGE_TAG_PREFIX + "1", useUnmergedTree = true).assertDoesNotExist()
    }

    @Test
    fun runMode_堆叠开关关闭保持平铺() {
        val flat = taskbarWidget(config = TaskbarConfig(stack = false))
        setContent(
            RecordingChannel(), CAPS_FULL.copy(taskbar = true),
            scheme = taskbarScheme(flat),
            taskbarItems = stackedItems(), taskbarSupported = true,
        )
        (0 until 5).forEach { i ->
            composeRule.onNodeWithTag(TASKBAR_ITEM_TAG_PREFIX + i.toString()).assertExists()
        }
        composeRule.onNodeWithTag(TASKBAR_BADGE_TAG_PREFIX + "0", useUnmergedTree = true).assertDoesNotExist()
    }

    @Test
    fun runMode_点按堆叠组弹窗口列表_点行激活() {
        val actions = CopyOnWriteArrayList<Pair<Long, Int>>()
        setContent(
            RecordingChannel(), CAPS_FULL.copy(taskbar = true),
            scheme = taskbarScheme(taskbarWidget()),
            taskbarItems = stackedItems(), taskbarSupported = true, taskbarActions = actions,
        )
        composeRule.onNodeWithTag(TASKBAR_ITEM_TAG_PREFIX + "0").performClick()
        composeRule.waitForIdle()
        composeRule.onNodeWithTag(TASKBAR_WINDOW_LIST_TAG).assertExists()
        composeRule.onNodeWithTag(TASKBAR_WINDOW_ROW_PREFIX + "1").assertExists()
        // 组点按本身不发动作（0.25.0 用户决策：点击=弹列表，点行=激活）
        assertEquals("堆叠组点按不应直接发动作", emptyList<Pair<Long, Int>>(), actions.toList())
        composeRule.onNodeWithTag(TASKBAR_WINDOW_ROW_PREFIX + "1").performClick()
        composeRule.waitForIdle()
        assertEquals(listOf(0x203L to ProtocolConsts.Taskbar.Action.ACTIVATE), actions.toList())
        composeRule.onNodeWithTag(TASKBAR_WINDOW_LIST_TAG).assertDoesNotExist()
    }

    @Test
    fun runMode_长按堆叠组弹列表_逐窗口关闭走二次确认() {
        val actions = CopyOnWriteArrayList<Pair<Long, Int>>()
        setContent(
            RecordingChannel(), CAPS_FULL.copy(taskbar = true),
            scheme = taskbarScheme(taskbarWidget()),
            taskbarItems = stackedItems(), taskbarSupported = true, taskbarActions = actions,
        )
        composeRule.onNodeWithTag(TASKBAR_ITEM_TAG_PREFIX + "0").performTouchInput { longClick() }
        composeRule.waitForIdle()
        composeRule.onNodeWithTag(TASKBAR_WINDOW_LIST_TAG).assertExists()
        // 长按语义：行尾「关闭」按钮（首行=A 窗口一）→ 二次确认 → CLOSE（0.24.0 决策延续）
        composeRule.onAllNodesWithText("关闭").onFirst().performClick()
        composeRule.waitForIdle()
        composeRule.onNodeWithText("确定关闭「A 窗口一」吗？").assertExists()
        composeRule.onNodeWithTag(TASKBAR_CLOSE_CONFIRM_TAG).performClick()
        composeRule.waitForIdle()
        assertEquals(listOf(0x201L to ProtocolConsts.Taskbar.Action.CLOSE), actions.toList())
    }

    @Test
    fun runMode_高度容纳多行时网格换行() {
        // 窄高组件+24dp 小格：任意屏宽下 12 条目必换行（网格模式 y 才会出现跨行差）
        val tall = Taskbar(
            id = 20L,
            rect = LayoutRect(0.02f, 0.02f, 0.2f, 0.42f),
            config = TaskbarConfig(iconSizeDp = 24),
        )
        setContent(
            RecordingChannel(), CAPS_FULL.copy(taskbar = true),
            scheme = taskbarScheme(tall),
            taskbarItems = gridItems(), taskbarSupported = true,
        )
        val nodes = (0 until 12).map { i ->
            composeRule.onNodeWithTag(TASKBAR_ITEM_TAG_PREFIX + i.toString()).fetchSemanticsNode()
        }
        val ys = nodes.map { it.positionInRoot.y }
        val xs = nodes.map { it.positionInRoot.x }
        // 格子自身像素宽=配置 iconSize（跨设备密度无关的行距阈值来源）
        val cellPx = nodes[0].size.width.toFloat()
        assertTrue("条目应换行成 ≥2 行（网格模式）", ys.max() - ys.min() > cellPx)
        // 行主序：首行条目 x 严格递增（从左到右）
        val firstRowXs = xs.filterIndexed { i, _ -> ys[i] == ys[0] }
        assertTrue("行内条目应从左到右", firstRowXs.zipWithNext().all { (a, b) -> b > a })
    }

    @Test
    fun editMode_任务栏属性面板_图标大小滑杆与堆叠开关回写() {
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        setContent(
            RecordingChannel(), CAPS_FULL.copy(taskbar = true), editing = true,
            drafts = drafts, scheme = taskbarScheme(taskbarWidget()),
        )
        composeRule.onNodeWithTag(taskbarTag(20L)).performClick()
        composeRule.onNodeWithText("属性").performClick()
        composeRule.waitForIdle()
        // 图标大小拉满 → 64dp（SetProgress a11y 链路，旋钮灵敏度同法）
        composeRule.onNodeWithTag(TASKBAR_ICON_SIZE_SLIDER_TAG)
            .performSemanticsAction(SemanticsActions.SetProgress) { it(TaskbarConfig.ICON_SIZE_MAX_DP.toFloat()) }
        composeRule.waitForIdle()
        // 堆叠开关关闭
        composeRule.onNodeWithTag(TASKBAR_STACK_SWITCH_TAG).performClick()
        composeRule.waitForIdle()
        val last = drafts.lastOrNull() ?: error("属性面板改动应产生草稿更新")
        val config = (last.findWidget(20L) as Taskbar).config
        assertEquals(TaskbarConfig.ICON_SIZE_MAX_DP, config.iconSizeDp)
        assertFalse(config.stack)
    }

    @Test
    fun settings_任务栏config往返与可加性默认值() {
        val widget = Taskbar(
            id = 7L, rect = LayoutRect(0.2f, 0.3f, 0.5f, 0.12f),
            config = TaskbarConfig(iconSizeDp = 56, stack = false),
        )
        assertEquals(widget, WorkspaceJson.parseWidget(WorkspaceJson.writeWidget(widget)))
        // 旧格式（0.24.0，无 config 键）=出厂默认（0.25.0 可加性，settings v4 不 bump）
        val old = WorkspaceJson.parseWidget(
            JSONObject("""{"type":"taskbar","id":9,"rect":{"x":0.1,"y":0.1,"w":0.5,"h":0.12}}"""),
        ) as Taskbar
        assertEquals(TaskbarConfig.DEFAULT, old.config)
        // 越界值钳制（iconSize 非法域内收、stack 布尔直读）
        val over = WorkspaceJson.parseWidget(
            JSONObject("""{"type":"taskbar","id":9,"rect":{"x":0.1,"y":0.1,"w":0.5,"h":0.12},"config":{"iconSize":999,"stack":false}}"""),
        ) as Taskbar
        assertEquals(TaskbarConfig.ICON_SIZE_MAX_DP, over.config.iconSizeDp)
        assertFalse(over.config.stack)
    }
    // ---------- 剪贴板组件（0.35.0；0.38.0 内嵌列表——组件面直接渲染历史，无二级弹层） ----------

    private fun clipboardWidget(
        id: Long = 20L,
        rect: LayoutRect = LayoutRect(0.3f, 0.05f, 0.4f, 0.4f),
    ) = Clipboard(id = id, rect = rect)

    private fun clipboardScheme(c: Clipboard) = scheme().copyPage0(scheme().pages[0].widgets + c)

    private fun clipboardTextEntry(id: Long = 5L, text: String = "剪贴板文本") = ClipboardEntry(
        id = id,
        kind = ClipboardEntryKind.TEXT,
        preview = text,
        charCount = text.length,
        width = 0,
        height = 0,
        byteSize = text.toByteArray().size,
        receivedAtMs = 1_000L + id,
    )

    private fun clipboardImageEntry(id: Long = 6L) = ClipboardEntry(
        id = id,
        kind = ClipboardEntryKind.IMAGE,
        preview = "图片 514×274",
        charCount = 0,
        width = 514,
        height = 274,
        byteSize = 4096,
        receivedAtMs = 2_000L + id,
    )

    @Test
    fun runMode_剪贴板渲染历史列表_点按条目直接粘贴() {
        val pastes = CopyOnWriteArrayList<Long>()
        setContent(
            RecordingChannel(), CAPS_CLIPBOARD,
            scheme = clipboardScheme(clipboardWidget()),
            clipboardEntries = listOf(clipboardTextEntry(5L), clipboardTextEntry(4L, "旧内容")),
            clipboardPastes = pastes,
        )
        composeRule.onNodeWithTag(WORKSPACE_CLIPBOARD_ITEM_TAG_PREFIX + "5").performClick()
        composeRule.waitForIdle()
        assertEquals(listOf(5L), pastes.toList())
        composeRule.onNodeWithText("· 2 条").assertExists()
    }

    @Test
    fun runMode_剪贴板点按首条_即粘贴最新一条() {
        val pastes = CopyOnWriteArrayList<Long>()
        setContent(
            RecordingChannel(), CAPS_CLIPBOARD,
            scheme = clipboardScheme(clipboardWidget()),
            clipboardEntries = listOf(clipboardTextEntry(5L, "最新"), clipboardTextEntry(4L, "旧内容")),
            clipboardPastes = pastes,
        )
        composeRule.onNodeWithTag(WORKSPACE_CLIPBOARD_ITEM_TAG_PREFIX + "5").performClick()
        composeRule.waitForIdle()
        assertEquals(listOf(5L), pastes.toList())
    }

    @Test
    fun runMode_剪贴板空历史_空态() {
        setContent(
            RecordingChannel(), CAPS_CLIPBOARD,
            scheme = clipboardScheme(clipboardWidget()),
            clipboardEntries = emptyList(),
        )
        composeRule.onNodeWithTag(WORKSPACE_CLIPBOARD_EMPTY_TAG).assertExists()
        composeRule.onNodeWithText("暂无内容", substring = true).assertExists()
    }

    @Test
    fun runMode_剪贴板caps缺失_仍显示历史但点按不粘贴() {
        val pastes = CopyOnWriteArrayList<Long>()
        setContent(
            RecordingChannel(), CAPS_FULL, // clipboardTables=false
            scheme = clipboardScheme(clipboardWidget()),
            clipboardEntries = listOf(clipboardTextEntry(5L)),
            clipboardPastes = pastes,
        )
        composeRule.onNodeWithTag(WORKSPACE_CLIPBOARD_ITEM_TAG_PREFIX + "5").assertExists()
        composeRule.onNodeWithTag(WORKSPACE_CLIPBOARD_ITEM_TAG_PREFIX + "5").performClick()
        composeRule.waitForIdle()
        assertEquals("caps 缺失时点按不应粘贴", emptyList<Long>(), pastes.toList())
    }

    @Test
    fun runMode_剪贴板长按条目_复制到手机与删除() {
        val copies = CopyOnWriteArrayList<Long>()
        val deletes = CopyOnWriteArrayList<Long>()
        setContent(
            RecordingChannel(), CAPS_CLIPBOARD,
            scheme = clipboardScheme(clipboardWidget()),
            clipboardEntries = listOf(clipboardTextEntry(5L)),
            clipboardCopies = copies, clipboardDeletes = deletes,
        )
        composeRule.onNodeWithTag(WORKSPACE_CLIPBOARD_ITEM_TAG_PREFIX + "5").performTouchInput { longClick() }
        composeRule.waitForIdle()
        composeRule.onNodeWithTag(WORKSPACE_CLIPBOARD_MENU_COPY_PREFIX + "5").performClick()
        composeRule.waitForIdle()
        assertEquals(listOf(5L), copies.toList())
        // 删除（菜单再次打开；假端口不真删条目）
        composeRule.onNodeWithTag(WORKSPACE_CLIPBOARD_ITEM_TAG_PREFIX + "5").performTouchInput { longClick() }
        composeRule.waitForIdle()
        composeRule.onNodeWithTag(WORKSPACE_CLIPBOARD_MENU_DELETE_PREFIX + "5").performClick()
        composeRule.waitForIdle()
        assertEquals(listOf(5L), deletes.toList())
    }

    @Test
    fun runMode_剪贴板图片条目长按_保存到相册() {
        val saves = CopyOnWriteArrayList<Long>()
        setContent(
            RecordingChannel(), CAPS_CLIPBOARD,
            scheme = clipboardScheme(clipboardWidget()),
            clipboardEntries = listOf(clipboardImageEntry(6L)),
            clipboardSaves = saves,
        )
        composeRule.onNodeWithTag(WORKSPACE_CLIPBOARD_ITEM_TAG_PREFIX + "6").performTouchInput { longClick() }
        composeRule.waitForIdle()
        composeRule.onNodeWithTag(WORKSPACE_CLIPBOARD_MENU_SAVE_PREFIX + "6").performClick()
        composeRule.waitForIdle()
        assertEquals(listOf(6L), saves.toList())
    }

    @Test
    fun runMode_剪贴板新条目到达自动置顶() {
        // E2E 回归（0.35.0 弹层用例适配组件内列表）：LazyColumn 按旧首项 key 锚定会把
        // prepend 的新条目藏在视口上方；列表在顶部附近时应自动回顶
        val entries = mutableStateListOf<ClipboardEntry>().apply {
            repeat(20) { add(clipboardTextEntry((100 + it).toLong(), "旧内容 $it")) }
        }
        setContent(
            RecordingChannel(), CAPS_CLIPBOARD,
            scheme = clipboardScheme(clipboardWidget(rect = LayoutRect(0.02f, 0.02f, 0.5f, 0.5f))),
            clipboardEntries = entries,
        )
        composeRule.waitForIdle()
        composeRule.onNodeWithTag(WORKSPACE_CLIPBOARD_ITEM_TAG_PREFIX + "100").assertIsDisplayed()
        entries.add(0, clipboardImageEntry(6L))
        composeRule.waitForIdle()
        composeRule.onNodeWithTag(WORKSPACE_CLIPBOARD_ITEM_TAG_PREFIX + "6").assertIsDisplayed()
    }

    @Test
    fun runMode_剪贴板粘贴状态与取消() {
        val cancels = CopyOnWriteArrayList<Boolean>()
        setContent(
            RecordingChannel(), CAPS_CLIPBOARD,
            scheme = clipboardScheme(clipboardWidget()),
            clipboardEntries = listOf(clipboardImageEntry(6L)),
            clipboardPasting = ClipboardPasteInfo(waitingAck = false, fraction = 0.4f),
            clipboardCancels = cancels,
        )
        composeRule.onNodeWithTag(WORKSPACE_CLIPBOARD_PASTING_TAG).assertExists()
        composeRule.onNodeWithTag(WORKSPACE_CLIPBOARD_CANCEL_TAG).performClick()
        composeRule.waitForIdle()
        assertEquals(listOf(true), cancels.toList())
    }

    @Test
    fun runMode_剪贴板等待ACK_不显示取消() {
        setContent(
            RecordingChannel(), CAPS_CLIPBOARD,
            scheme = clipboardScheme(clipboardWidget()),
            clipboardEntries = listOf(clipboardImageEntry(6L)),
            clipboardPasting = ClipboardPasteInfo(waitingAck = true, fraction = null),
        )
        composeRule.onNodeWithTag(WORKSPACE_CLIPBOARD_PASTING_TAG).assertExists()
        composeRule.onNodeWithTag(WORKSPACE_CLIPBOARD_CANCEL_TAG).assertDoesNotExist()
    }

    @Test
    fun editMode_剪贴板属性面板形状回写草稿() {
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        setContent(
            RecordingChannel(), CAPS_CLIPBOARD, editing = true, drafts = drafts,
            scheme = clipboardScheme(clipboardWidget()),
        )
        composeRule.onNodeWithTag(clipboardTag(20L)).performClick()
        composeRule.onNodeWithText("属性").performClick()
        composeRule.waitForIdle()
        composeRule.onNodeWithText("胶囊").performClick()
        composeRule.waitForIdle()
        val last = drafts.lastOrNull() ?: error("属性面板改动应产生草稿更新")
        assertEquals(ButtonShape.PILL, (last.findWidget(20L) as Clipboard).shape)
    }

    @Test
    fun editMode_picker放置剪贴板_自动选中且二次放置灰显() {
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        setContent(RecordingChannel(), CAPS_CLIPBOARD, editing = true, drafts = drafts)
        composeRule.onNodeWithText("＋ 添加组件").performClick()
        composeRule.waitForIdle()
        composeRule.onNodeWithTag(PICKER_CLIPBOARD_ROW_TAG).performScrollTo().performClick()
        composeRule.waitForIdle()
        val last = drafts.lastOrNull() ?: error("放置应产生草稿更新")
        val clipboard = last.pages[0].widgets.filterIsInstance<Clipboard>().firstOrNull()
            ?: error("草稿应包含剪贴板组件")
        assertTrue("新组件 id 恒为正", clipboard.id > 0L)
        assertEquals("新放置默认方角", ButtonShape.RECT, clipboard.shape)
        // 再开 picker：已放置 → 剪贴板行灰显（dedupKey 哨兵，每页至多一个）
        composeRule.onNodeWithText("＋ 添加组件").performClick()
        composeRule.waitForIdle()
        composeRule.onNodeWithTag(PICKER_CLIPBOARD_ROW_TAG).performScrollTo().assertIsNotEnabled()
    }

    @Test
    fun editMode_picker剪贴板行_caps不支持灰显() {
        setContent(RecordingChannel(), CAPS_FULL, editing = true) // clipboardPaste=false
        composeRule.onNodeWithText("＋ 添加组件").performClick()
        composeRule.waitForIdle()
        composeRule.onNodeWithTag(PICKER_CLIPBOARD_ROW_TAG).performScrollTo().assertIsNotEnabled()
    }

    @Test
    fun settings_剪贴板serde往返与旧格式兼容() {
        val widget = Clipboard(
            id = 7L, rect = LayoutRect(0.2f, 0.3f, 0.4f, 0.4f),
            shape = ButtonShape.RECT,
        )
        assertEquals(widget, WorkspaceJson.parseWidget(WorkspaceJson.writeWidget(widget)))
        // 0.35.0 旧文件含 config.tap（0.38.0 退役）：读入忽略，不破坏解析
        val legacy = WorkspaceJson.parseWidget(
            JSONObject(
                """{"type":"clipboard","id":9,"rect":{"x":0.1,"y":0.1,"w":0.4,"h":0.4},""" +
                    """"shape":"pill","config":{"tap":"latest"}}""",
            ),
        ) as Clipboard
        assertEquals(9L, legacy.id)
        assertEquals(ButtonShape.PILL, legacy.shape)
        // config 缺失（可加性）同样正常
        val plain = WorkspaceJson.parseWidget(
            JSONObject("""{"type":"clipboard","id":9,"rect":{"x":0.1,"y":0.1,"w":0.4,"h":0.4}}"""),
        )
        assertEquals(legacy, plain)
    }

    @Test
    fun runMode_自定义键长按唤出编辑器_CanvasNode长按接线() {
        val edits = CopyOnWriteArrayList<Long>()
        setContent(RecordingChannel(), CAPS_FULL, customEdits = edits)
        composeRule.onNodeWithTag(customTag(CUSTOM_ID)).performTouchInput { longClick() }
        composeRule.waitForIdle()
        assertEquals(listOf(CUSTOM_ID), edits.toList())
    }

    // ---------- 多页画布（0.27.0） ----------

    /** 双页方案：第 0 页=fixture 三组件；第 1 页=触摸板左半 + 预置「音量−」(presetId=2)。 */
    private fun twoPageScheme() = LayoutScheme(
        id = 10L, name = "测试", orientation = SchemeOrientation.LANDSCAPE,
        pages = listOf(
            CanvasPage(touchpad = LayoutRect(0f, 0.55f, 1f, 0.45f), widgets = scheme().pages[0].widgets),
            CanvasPage(
                touchpad = LayoutRect(0f, 0f, 0.5f, 1f),
                widgets = listOf(
                    Action(id = 4L, rect = LayoutRect(0.7f, 0.2f, 0.2f, 0.2f), trigger = HotkeyBinding.Preset(2)),
                ),
            ),
        ),
    )

    @Test
    fun runMode_单页方案不显示页点指示器() {
        setContent(RecordingChannel(), CAPS_FULL)
        composeRule.onNodeWithTag(PAGE_INDICATOR_TAG).assertDoesNotExist()
    }

    @Test
    fun runMode_多页方案显示页点_点按切页_跨页组件隔离() {
        setContent(RecordingChannel(), CAPS_FULL, scheme = twoPageScheme())
        composeRule.onNodeWithTag(PAGE_INDICATOR_TAG).assertExists()
        // 第 1 页组件可见、第 2 页组件不可见
        composeRule.onNodeWithTag(presetTag(1L)).assertExists()
        composeRule.onNodeWithTag(presetTag(2L)).assertDoesNotExist()
        // 点页点 2 → 切页
        composeRule.onNodeWithTag(PAGE_DOT_TAG_PREFIX + "1").performClick()
        composeRule.waitForIdle()
        composeRule.onNodeWithTag(presetTag(2L)).assertExists()
        composeRule.onNodeWithTag(presetTag(1L)).assertDoesNotExist()
    }

    @Test
    fun runMode_切页后点按发送当前页绑定() {
        val channel = RecordingChannel()
        setContent(channel, CAPS_FULL, scheme = twoPageScheme())
        composeRule.onNodeWithTag(PAGE_DOT_TAG_PREFIX + "1").performClick()
        composeRule.waitForIdle()
        composeRule.onNodeWithTag(presetTag(2L)).assertIsEnabled().performClick()
        assertEquals(1, channel.events.size)
        val event = channel.events[0] as InputEvent.HotkeyTrigger
        assertEquals(2, event.presetId)
    }

    @Test
    fun runMode_空白区横滑翻页() {
        setContent(RecordingChannel(), CAPS_FULL, scheme = twoPageScheme())
        // 空白落点=(0.35w, 0.45h)：低于组件带(y≤0.3)、高于触摸板(y≥0.55)
        composeRule.onNodeWithTag(WORKSPACE_CANVAS_TAG).performTouchInput {
            swipe(Offset(width * 0.85f, height * 0.45f), Offset(width * 0.15f, height * 0.45f))
        }
        composeRule.waitForIdle()
        composeRule.onNodeWithTag(presetTag(2L)).assertExists()
        composeRule.onNodeWithTag(presetTag(1L)).assertDoesNotExist()
    }

    @Test
    fun runMode_触摸板区横滑不翻页() {
        setContent(RecordingChannel(), CAPS_FULL, scheme = twoPageScheme())
        // 触摸板矩形内滑动（fake 槽位不消费，命中测试排除法让位）
        composeRule.onNodeWithTag(WORKSPACE_CANVAS_TAG).performTouchInput {
            swipe(Offset(width * 0.8f, height * 0.8f), Offset(width * 0.2f, height * 0.8f))
        }
        composeRule.waitForIdle()
        composeRule.onNodeWithTag(presetTag(1L)).assertExists()
        composeRule.onNodeWithTag(presetTag(2L)).assertDoesNotExist()
    }

    @Test
    fun editMode_页点加页_复制触摸板_空组件() {
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        setContent(RecordingChannel(), CAPS_FULL, editing = true, drafts = drafts)
        composeRule.onNodeWithTag(PAGE_ADD_TAG).performClick()
        composeRule.waitForIdle()
        val last = drafts.lastOrNull() ?: error("加页应产生草稿更新")
        assertEquals(2, last.pages.size)
        assertEquals("新页触摸板复制当前页", last.pages[0].touchpad, last.pages[1].touchpad)
        assertTrue("新页无组件", last.pages[1].widgets.isEmpty())
    }

    @Test
    fun editMode_长按页点删页_二次确认后生效() {
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        setContent(RecordingChannel(), CAPS_FULL, editing = true, drafts = drafts, scheme = twoPageScheme())
        composeRule.onNodeWithTag(PAGE_DOT_TAG_PREFIX + "1").performTouchInput { longClick() }
        composeRule.waitForIdle()
        composeRule.onNodeWithTag(WORKSPACE_PAGE_DELETE_CONFIRM_TAG).assertExists()
        composeRule.onNodeWithText("删除").performClick()
        composeRule.waitForIdle()
        val last = drafts.lastOrNull() ?: error("删页应产生草稿更新")
        assertEquals(1, last.pages.size)
    }

    @Test
    fun editMode_切页清空选中() {
        setContent(RecordingChannel(), CAPS_FULL, editing = true, scheme = twoPageScheme())
        // 选中第 1 页组件 → 工具栏出现「属性」
        composeRule.onNodeWithTag(presetTag(1L)).performClick()
        composeRule.waitForIdle()
        composeRule.onAllNodesWithText("属性").onFirst().assertExists()
        // 切到第 2 页 → 选中清空，「属性」消失
        composeRule.onNodeWithTag(PAGE_DOT_TAG_PREFIX + "1").performClick()
        composeRule.waitForIdle()
        composeRule.onAllNodesWithText("属性").assertCountEquals(0)
    }

    @Test
    fun settings_页结构双格式_单页写出与0_26_x逐字段一致() {
        val single = WorkspaceJson.writeScheme(scheme())
        assertFalse("单页方案不写 pages 键", single.has("pages"))
        assertTrue(single.has("touchpad") && single.has("widgets"))
        assertEquals(scheme().pages[0].touchpad, WorkspaceJson.parseScheme(single)?.pages?.get(0)?.touchpad)
    }

    @Test
    fun settings_触摸板移除_显式null往返且键缺失仍视为畸形() {
        val removed = scheme().copy(
            pages = listOf(CanvasPage(touchpad = null, widgets = scheme().pages[0].widgets)),
        )
        val written = WorkspaceJson.writeScheme(removed)
        assertTrue("移除写显式 null 键", written.has("touchpad") && written.isNull("touchpad"))
        val parsed = WorkspaceJson.parseScheme(written)
        assertEquals(1, parsed?.pages?.size)
        assertNull(parsed?.pages?.get(0)?.touchpad)
        assertEquals(removed.pages[0].widgets, parsed?.pages?.get(0)?.widgets)
        // 键缺失=畸形页（防御语义不变，不能与「显式 null=已移除」混用）
        val missing = JSONObject(written.toString()).apply { remove("touchpad") }
        assertNull(WorkspaceJson.parsePage(missing))
    }

    @Test
    fun settings_页结构双格式_多页写出含pages与旧字段镜像() {
        val written = WorkspaceJson.writeScheme(twoPageScheme())
        assertTrue(written.has("pages"))
        assertEquals(2, written.optJSONArray("pages")!!.length())
        // 旧字段镜像第 1 页（旧版 App 读新文件仍可用第 1 页）
        assertEquals(
            twoPageScheme().pages[0].touchpad,
            WorkspaceJson.parseRect(written.optJSONObject("touchpad")),
        )
        // 往返
        val parsed = WorkspaceJson.parseScheme(written)
        assertEquals(2, parsed?.pages?.size)
        assertEquals(twoPageScheme().pages, parsed?.pages)
    }

    @Test
    fun settings_旧格式无pages解析为单页_畸形页跳过回退旧字段() {
        // 0.26.x 旧格式（无 pages 键）
        val legacy = JSONObject(
            """{"id":7,"name":"旧","orientation":"landscape",
                "touchpad":{"x":0,"y":0.5,"w":1,"h":0.5},
                "widgets":[{"type":"action","id":3,"shape":"pill",
                            "rect":{"x":0.1,"y":0.1,"w":0.1,"h":0.14},"trigger":{"preset":1}}]}""",
        )
        val parsed = WorkspaceJson.parseScheme(legacy)
        assertEquals(1, parsed?.pages?.size)
        assertEquals(LayoutRect(0f, 0.5f, 1f, 0.5f), parsed?.pages?.get(0)?.touchpad)
        assertEquals(1, parsed?.pages?.get(0)?.widgets?.size)
        // pages 全部畸形（缺触摸板）→ 回退旧字段单页
        val fallback = legacy.put(
            "pages",
            org.json.JSONArray().put(JSONObject().put("widgets", org.json.JSONArray())),
        )
        val parsedFallback = WorkspaceJson.parseScheme(fallback)
        assertEquals(1, parsedFallback?.pages?.size)
        assertEquals(LayoutRect(0f, 0.5f, 1f, 0.5f), parsedFallback?.pages?.get(0)?.touchpad)
    }

    // ---- 0.36.0 文件夹组件 ----

    @Test
    fun settings_文件夹serde往返与可加性默认值() {
        val folder = Folder(
            id = 9L,
            rect = LayoutRect(0.1f, 0.1f, 0.3f, 0.2f),
            shape = ButtonShape.RECT,
            config = FolderConfig(
                mode = FolderConfig.MODE_CARD,
                folderId = FOLDER_ROOT_A,
                tapAction = FolderConfig.TAP_PREVIEW,
            ),
        )
        val json = WorkspaceJson.writeWidget(folder)
        assertEquals(CanvasWidget.TYPE_FOLDER, json.optString("type"))
        assertEquals(folder, WorkspaceJson.parseWidget(json))
        // config 缺失 → 默认 dock
        val noConfig = JSONObject(
            """{"type":"folder","id":10,"shape":"pill","rect":{"x":0.1,"y":0.1,"w":0.2,"h":0.2}}""",
        )
        assertEquals(FolderConfig.DEFAULT, (WorkspaceJson.parseWidget(noConfig) as Folder).config)
        // 未知 mode/tap 与畸形 folderId → 归一化默认
        val bad = JSONObject(
            """{"type":"folder","id":11,"shape":"pill","rect":{"x":0.1,"y":0.1,"w":0.2,"h":0.2},
                "config":{"mode":"wat","folder":"1234","tap":"wat"}}""",
        )
        val normalized = (WorkspaceJson.parseWidget(bad) as Folder).config
        assertEquals(FolderConfig.MODE_DOCK, normalized.mode)
        assertEquals(null, normalized.folderId)
        assertEquals(FolderConfig.TAP_OPEN, normalized.tapAction)
    }

    @Test
    fun runMode_文件夹dock渲染root磁贴_点按打开浏览弹层() {
        val listing = folderListing(folderDir("src"), folderFile("readme.md"))
        setContent(
            channel = RecordingChannel(),
            caps = CAPS_FOLDER,
            scheme = folderScheme(),
            folderSupported = true,
            folderRoots = folderRoots(),
            folderListings = mapOf("$FOLDER_ROOT_A\u0000" to listing),
        )
        composeRule.onNodeWithTag(folderTag(20L)).assertExists()
        composeRule.onNodeWithTag(FOLDER_TILE_TAG_PREFIX + "0").performClick()
        composeRule.onNodeWithTag(WORKSPACE_FOLDER_SHEET_TAG).assertExists()
        composeRule.onNodeWithTag(FOLDER_SHEET_ROW_TAG_PREFIX + "0").assertExists()
        composeRule.onNodeWithTag(FOLDER_SHEET_ROW_TAG_PREFIX + "1").assertExists()
        composeRule.onNodeWithTag(FOLDER_ROOT_TAG_PREFIX + "1").assertExists()
    }

    @Test
    fun runMode_文件夹shortcut点按_直接PC资源管理器打开() {
        val opened = CopyOnWriteArrayList<String>()
        setContent(
            channel = RecordingChannel(),
            caps = CAPS_FOLDER,
            scheme = folderScheme(FolderConfig(mode = FolderConfig.MODE_SHORTCUT)),
            folderSupported = true,
            folderRoots = folderRoots(),
            folderOpenFolders = opened,
        )
        composeRule.onNodeWithTag(FOLDER_TILE_TAG_PREFIX + "1").performClick()
        assertEquals(listOf("$FOLDER_ROOT_B|"), opened)
        composeRule.onNodeWithTag(WORKSPACE_FOLDER_SHEET_TAG).assertDoesNotExist()
    }

    @Test
    fun runMode_文件夹inline文件点按_按配置下载() {
        val downloads = CopyOnWriteArrayList<String>()
        val roots = folderRoots()
        setContent(
            channel = RecordingChannel(),
            caps = CAPS_FOLDER,
            scheme = folderScheme(
                FolderConfig(
                    mode = FolderConfig.MODE_INLINE,
                    folderId = FOLDER_ROOT_A,
                    tapAction = FolderConfig.TAP_DOWNLOAD,
                ),
                rect = LayoutRect(0.02f, 0.02f, 0.4f, 0.4f),
            ),
            folderSupported = true,
            folderRoots = roots,
            folderListings = mapOf("$FOLDER_ROOT_A\u0000" to folderListing(folderFile("a.txt"))),
            folderDownloads = downloads,
        )
        composeRule.onNodeWithTag(FOLDER_INLINE_ROW_TAG_PREFIX + "0").performClick()
        assertEquals(listOf("$FOLDER_ROOT_A|a.txt"), downloads)
    }

    @Test
    fun runMode_文件夹inline目录进入与返回() {
        val requests = CopyOnWriteArrayList<Triple<String, String, Int>>()
        val roots = folderRoots()
        setContent(
            channel = RecordingChannel(),
            caps = CAPS_FOLDER,
            scheme = folderScheme(
                FolderConfig(mode = FolderConfig.MODE_INLINE, folderId = FOLDER_ROOT_A),
                rect = LayoutRect(0.02f, 0.02f, 0.4f, 0.4f),
            ),
            folderSupported = true,
            folderRoots = roots,
            folderListings = mapOf(
                "$FOLDER_ROOT_A\u0000" to folderListing(folderDir("src")),
                "$FOLDER_ROOT_A\u0000src" to folderListing(folderFile("main.kt")),
            ),
            folderListingRequests = requests,
        )
        composeRule.onNodeWithText("src").assertExists()
        composeRule.onNodeWithTag(FOLDER_INLINE_ROW_TAG_PREFIX + "0").performClick()
        composeRule.waitForIdle()
        assertTrue("requests=$requests", requests.any { it.second == "src" })
        // 内嵌列表表头=单一命中区：点标题开菜单 → 「返回上级」（边缘分体按钮真机/测试均收不到点按）
        composeRule.onNodeWithTag(FOLDER_INLINE_TITLE_TAG).performClick()
        composeRule.waitForIdle()
        composeRule.onNodeWithTag(FOLDER_INLINE_UP_TAG).performClick()
        composeRule.waitForIdle()
        composeRule.onNodeWithText("src").assertExists()
        assertTrue("requests=$requests", requests.count { it.second == "" } >= 2)
    }

    @Test
    fun runMode_文件夹card绑定失效_显示不可用且不开弹层() {
        setContent(
            channel = RecordingChannel(),
            caps = CAPS_FOLDER,
            scheme = folderScheme(
                FolderConfig(
                    mode = FolderConfig.MODE_CARD,
                    folderId = "c".repeat(32),
                ),
            ),
            folderSupported = true,
            folderRoots = folderRoots(),
        )
        composeRule.onNodeWithText("文件夹不可用").assertExists()
        composeRule.onNodeWithTag(folderTag(20L)).performClick()
        composeRule.onNodeWithTag(WORKSPACE_FOLDER_SHEET_TAG).assertDoesNotExist()
    }

    @Test
    fun runMode_文件夹断线或未配置_渲染提示不崩溃() {
        setContent(
            channel = RecordingChannel(),
            caps = CAPS_FOLDER,
            scheme = folderScheme(),
            folderSupported = false,
            folderRoots = emptyList(),
        )
        composeRule.onNodeWithTag(folderTag(20L)).assertExists()
        // 未连接提示（无弹层/无根磁贴）
        composeRule.onNodeWithTag(FOLDER_TILE_TAG_PREFIX + "0").assertDoesNotExist()
    }

    // ---------- 0.42.0 磁贴板 ----------

    @Test
    fun runMode_磁贴板渲染分组与跨格_点按下发boardId和tileId() {
        val actions = CopyOnWriteArrayList<Pair<String, Int>>()
        setContent(
            channel = RecordingChannel(),
            caps = CAPS_TILES,
            scheme = tileBoardScheme(boardId = TILE_BOARD_A),
            tileBoards = tileBoards(),
            tileDefaultBoardId = TILE_BOARD_A,
            tileSupported = true,
            tileActions = actions,
        )
        composeRule.onNodeWithText("资源管理器").assertExists()
        composeRule.onNodeWithTag(tileBoardTag(42L)).assertExists()
        composeRule.onNodeWithTag(TILE_BOARD_CELL_TAG_PREFIX + TILE_BOARD_A.take(8) + "_1")
            .performClick()
        composeRule.waitForIdle()
        assertEquals(listOf(TILE_BOARD_A to 1), actions.toList())
    }

    @Test
    fun runMode_磁贴无图标_不渲染标题首字占位() {
        setContent(
            channel = RecordingChannel(),
            caps = CAPS_TILES,
            scheme = tileBoardScheme(boardId = TILE_BOARD_A),
            tileBoards = tileBoards(),
            tileDefaultBoardId = TILE_BOARD_A,
            tileSupported = true,
        )
        // 标题照常渲染；无图标时不再以标题首字（「记」「资」）占位
        composeRule.onNodeWithText("记事本").assertExists()
        composeRule.onNodeWithText("资源管理器").assertExists()
        composeRule.onNodeWithText("记").assertDoesNotExist()
        composeRule.onNodeWithText("资").assertDoesNotExist()
    }

    @Test
    fun runMode_磁贴板未绑定_跟随PC默认板() {
        setContent(
            channel = RecordingChannel(),
            caps = CAPS_TILES,
            scheme = tileBoardScheme(boardId = null),
            tileBoards = tileBoards(),
            tileDefaultBoardId = TILE_BOARD_B,
            tileSupported = true,
        )
        // 板名不在画布渲染；B 板磁贴 4「音乐」在 2/1 行，应可见且不显示 A 板内容
        composeRule.onNodeWithText("音乐").assertExists()
        composeRule.onNodeWithText("记事本").assertDoesNotExist()
        composeRule.onNodeWithTag(TILE_BOARD_CELL_TAG_PREFIX + TILE_BOARD_B.take(8) + "_4")
            .assertExists()
    }

    @Test
    fun runMode_磁贴板绑定失效_显示不存在() {
        setContent(
            channel = RecordingChannel(),
            caps = CAPS_TILES,
            scheme = tileBoardScheme(boardId = "cc".repeat(16)),
            tileBoards = tileBoards(),
            tileDefaultBoardId = TILE_BOARD_A,
            tileSupported = true,
        )
        composeRule.onNodeWithText("磁贴板不存在").assertExists()
    }

    @Test
    fun runMode_磁贴板未连接_显示提示不崩溃() {
        setContent(
            channel = RecordingChannel(),
            caps = CAPS_TILES,
            scheme = tileBoardScheme(),
            tileBoards = emptyList(),
            tileSupported = false,
        )
        composeRule.onNodeWithText("未连接").assertExists()
    }

    @Test
    fun runMode_磁贴板caps缺失灰显() {
        setContent(
            channel = RecordingChannel(),
            caps = CAPS_NONE,
            scheme = tileBoardScheme(),
            tileBoards = tileBoards(),
            tileSupported = true,
        )
        // 运行态外层不挂点击（clickable=editing），灰显由内容区提示表达
        composeRule.onNodeWithText("PC 不支持磁贴板").assertExists()
        composeRule.onNodeWithTag(tileBoardTag(42L)).assertExists()
        composeRule.onNodeWithTag(TILE_BOARD_CELL_TAG_PREFIX + TILE_BOARD_A.take(8) + "_1")
            .assertDoesNotExist()
    }

    @Test
    fun runMode_磁贴板显示板头与默认徽标() {
        setContent(
            channel = RecordingChannel(),
            caps = CAPS_TILES,
            scheme = tileBoardScheme(boardId = TILE_BOARD_A),
            tileBoards = tileBoards(),
            tileDefaultBoardId = TILE_BOARD_A,
            tileSupported = true,
        )
        composeRule.onNodeWithTag(TILE_BOARD_HEADER_TAG).assertExists()
        composeRule.onNodeWithText("工作").assertExists()
        composeRule.onNodeWithText("默认").assertExists()
        composeRule.onNodeWithText("已同步").assertExists()
    }

    @Test
    fun runMode_空磁贴板显示空态标签() {
        val emptyBoards = listOf(
            TileBoardView(id = TILE_BOARD_A, name = "空板", columns = 4, tiles = emptyList()),
        )
        setContent(
            channel = RecordingChannel(),
            caps = CAPS_TILES,
            scheme = tileBoardScheme(boardId = TILE_BOARD_A),
            tileBoards = emptyBoards,
            tileDefaultBoardId = TILE_BOARD_A,
            tileSupported = true,
        )
        composeRule.onNodeWithTag(TILE_BOARD_EMPTY_TAG).assertExists()
        composeRule.onNodeWithText("磁贴板为空").assertExists()
        composeRule.onNodeWithTag(TILE_BOARD_CELL_TAG_PREFIX + TILE_BOARD_A.take(8) + "_1")
            .assertDoesNotExist()
    }

    @Test
    fun settings_磁贴板serde往返与非法板id回退默认() {
        val widget = TileBoard(
            id = 42L,
            rect = LayoutRect(0.2f, 0.1f, 0.6f, 0.45f),
            shape = ButtonShape.PILL,
            config = TileBoardConfig(TILE_BOARD_A),
        )
        assertEquals(widget, WorkspaceJson.parseWidget(WorkspaceJson.writeWidget(widget)))
        // 非法/大写 board 归一化：解析后回 null=跟随 PC 默认板
        val upper = WorkspaceJson.parseWidget(
            JSONObject(
                """{"type":"tileboard","id":9,"rect":{"x":0.1,"y":0.1,"w":0.4,"h":0.4},""" +
                    """"config":{"board":"${TILE_BOARD_A.uppercase()}"}}""",
            ),
        ) as TileBoard
        assertEquals(TILE_BOARD_A, upper.config.boardId)
        val invalid = WorkspaceJson.parseWidget(
            JSONObject(
                """{"type":"tileboard","id":9,"rect":{"x":0.1,"y":0.1,"w":0.4,"h":0.4},""" +
                    """"config":{"board":"bad"}}""",
            ),
        ) as TileBoard
        assertNull(invalid.config.boardId)
    }
}
