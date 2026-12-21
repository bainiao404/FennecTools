package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import android.net.Uri
import android.util.LruCache
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import com.fennectools.core.clipboard.ClipboardController
import com.fennectools.core.clipboard.ClipboardItem
import com.fennectools.core.clipboard.ThumbnailLoader
import com.fennectools.core.chat.FileTransferUi
import com.fennectools.feature.touchpad.TouchpadGestureArea
import com.fennectools.core.workspace.ClipboardEntry
import com.fennectools.core.workspace.ClipboardEntryKind
import com.fennectools.core.workspace.ClipboardPasteInfo
import com.fennectools.core.workspace.ClipboardPort
import com.fennectools.core.workspace.CustomKeyPort
import com.fennectools.core.workspace.DefaultSchemes
import com.fennectools.core.workspace.FolderDownloadInfo
import com.fennectools.core.workspace.FolderListing
import com.fennectools.core.workspace.FolderPort
import com.fennectools.feature.workspace.HotkeyEditorDialog
import com.fennectools.core.workspace.IconPort
import com.fennectools.core.workspace.LayoutScheme
import com.fennectools.core.workspace.SchemeEditorPort
import com.fennectools.feature.workspace.SchemeManagementSheet
import com.fennectools.core.workspace.SoundPort
import com.fennectools.core.workspace.TaskbarItem
import com.fennectools.core.workspace.TaskbarPort
import com.fennectools.core.workspace.TileBoardPort
import com.fennectools.core.workspace.TileLiveStateView
import com.fennectools.core.workspace.VibePort
import com.fennectools.core.workspace.VibeSegment
import com.fennectools.feature.workspace.WorkspaceScreen
import com.fennectools.core.protocol.CustomHotkey
import com.fennectools.core.protocol.InputEvent
import com.fennectools.core.transport.LinkInputChannel

/**
 * S4：自定义工作台页装配（自 MainActivity 抽出）。
 *
 * WorkspaceScreen 的九域端口在此实现：草稿/自定义键/音效/图标/震动/任务栏/
 * 剪贴板/文件夹/磁贴。页面内部持有快捷键编辑弹层与缩略图 LRU；方案管理弹层
 * 由 AppShell 顶栏 chip 驱动，状态经参数传入。
 */
@Composable
fun WorkspacePage(
    graph: AppGraph,
    channel: LinkInputChannel,
    scheme: LayoutScheme,
    editing: Boolean,
    schemeSheetVisible: Boolean,
    onDismissSchemeSheet: () -> Unit,
    onCopyText: (ClipboardController, ClipboardItem) -> Unit,
    onSaveImage: (ClipboardController, ClipboardItem) -> Unit,
    onToast: (Boolean, String) -> Unit,
) {
    val session = graph.session
    val settings = graph.settings
    // 自定义快捷键编辑弹窗（0.7.0）：target=null 表示新建
    var editorVisible by remember { mutableStateOf(false) }
    var editorTarget by remember { mutableStateOf<CustomHotkey?>(null) }
    // 0.35.0：剪贴板组件缩略图 LRU（key=id:receivedAt:byteSize，防 id 复用旧图）
    val clipboardThumbCache = remember { LruCache<String, ImageBitmap>(64) }

    WorkspaceScreen(
        channel = channel,
        caps = session.peerCaps.value,
        scheme = scheme,
        editing = editing,
        customHotkeys = settings.customHotkeys,
        touchpad = { mod ->
            TouchpadGestureArea(
                channel = channel,
                config = settings.config,
                enabled = !editing,
                modifier = mod,
            )
        },
        // 装配端口（0.18.0）：七域收拢为端口对象——草稿/自定义键/音效/图标/震动/任务栏/剪贴板
        editor = object : SchemeEditorPort {
            override fun onDraftChange(scheme: LayoutScheme) = settings.schemeLibrary.updateDraft(scheme)
            override fun save() = settings.schemeLibrary.saveDraft()
            override fun cancel() = settings.schemeLibrary.discardDraft()
            override fun saveAsNew(name: String) = settings.schemeLibrary.saveDraftAsNew(name)
        },
        customKeys = object : CustomKeyPort {
            override fun edit(key: CustomHotkey) {
                editorTarget = key
                editorVisible = true
            }

            override fun create() {
                editorTarget = null
                editorVisible = true
            }
        },
        // 触发反馈（0.18.0 统一回调）：音效/震动两通道独立分发——
        // 总开关只管触发路径（soundEnabled/vibrationEnabled），弹层试听/试震不受限
        onTriggerFeedback = { feedback ->
            feedback.sound?.takeIf { settings.soundEnabled }?.let {
                graph.soundPlayer.play(it, feedback.soundGain)
            }
            feedback.vibration?.takeIf { settings.vibrationEnabled }?.let {
                graph.vibrationPlayer.play(it, feedback.vibeGain)
            }
        },
        // 音效端口（0.15.0 语义）：播放/试听/导入/删除全走 app 层 SoundEffectPlayer
        sound = object : SoundPort {
            override val items get() = graph.soundPlayer.sounds
            override val globalGain get() = settings.soundVolume
            override fun preview(id: String, gain: Float?) {
                graph.soundPlayer.play(id, gain)
            }

            override fun delete(id: String) {
                graph.soundPlayer.deleteSound(id)
            }

            override fun import(uri: Uri) = graph.soundPlayer.importSound(uri)
        },
        // 图标端口（0.16.0）：列表/位图解析/导入/删除全走 app 层 IconStore
        icon = object : IconPort {
            override val items get() = graph.iconStore.icons
            override fun resolve(id: String) = graph.iconStore.resolveIcon(id)
            override fun delete(id: String) {
                graph.iconStore.deleteIcon(id)
            }

            override fun import(uri: Uri) = graph.iconStore.importIcon(uri)
        },
        // 震动端口（0.17.0）：播放/试震/编辑器保存/删除全走 app 层 VibrationPlayer
        vibe = object : VibePort {
            override val items get() = graph.vibrationPlayer.patterns
            override val globalGain get() = settings.vibrationIntensity
            override val supportsAmplitudeControl
                get() = graph.vibrationPlayer.supportsAmplitudeControl
            override fun preview(id: String, gain: Float?) {
                graph.vibrationPlayer.play(id, gain)
            }

            override fun previewDraft(segments: List<VibeSegment>, gain: Float) {
                graph.vibrationPlayer.playSegments(segments, gain)
            }

            override fun delete(id: String) {
                graph.vibrationPlayer.deleteCustomPattern(id)
            }

            // 同步 IO（写 vibes/*.json），VibePickSheet 内部切 IO 线程调用
            override fun saveCustom(name: String, segments: List<VibeSegment>) =
                graph.vibrationPlayer.saveCustomPattern(name, segments)
        },
        // 任务栏端口（0.24.0）：快照转接、动作走事件通道、图标走 TaskbarIconStore
        taskbar = object : TaskbarPort {
            override val items
                get() = session.taskbarItems.value.map {
                    TaskbarItem(it.id, it.state, it.iconId, it.title)
                }
            override val supported
                get() = channel != null && session.peerCaps.value.taskbar

            override fun resolveIcon(iconId: String): ImageBitmap? {
                // 读 revision 订阅图标到货（resolveIcon 本身纯缓存查询）
                graph.taskbarIcons.revision
                return graph.taskbarIcons.resolveIcon(iconId)
            }

            override fun sendAction(id: Long, action: Int) {
                channel.send(InputEvent.TaskbarAction(id, action))
            }
        },
        // 剪贴板端口（0.35.0）：历史只读投影 + 快捷粘贴/复制/存相册/删除
        clipboard = object : ClipboardPort {
            override val items: List<ClipboardEntry>
                get() = session.clipboard.items.map { item ->
                    val image = item.kind == ClipboardItem.Kind.IMAGE
                    ClipboardEntry(
                        id = item.id,
                        kind = if (image) ClipboardEntryKind.IMAGE else ClipboardEntryKind.TEXT,
                        preview = if (image) {
                            "图片 ${item.width}×${item.height}"
                        } else {
                            item.preview(160)
                        },
                        charCount = item.text?.length ?: 0,
                        width = item.width,
                        height = item.height,
                        byteSize = item.byteSize,
                        receivedAtMs = item.receivedAtMs,
                        table = item.table,
                        pinned = item.pinned,
                        contentReady = item.contentReady,
                    )
                }

            override val selectedTable: Int
                get() = session.clipboard.selectedTable.value

            override fun selectTable(table: Int) = session.clipboard.selectTable(table)

            override val pasting: ClipboardPasteInfo?
                get() = session.clipboard.pasting.value?.let {
                    ClipboardPasteInfo(waitingAck = it.waitingAck, fraction = it.fraction)
                }

            override fun thumbnail(entry: ClipboardEntry): ImageBitmap? {
                val key = "${entry.id}:${entry.receivedAtMs}:${entry.byteSize}"
                clipboardThumbCache.get(key)?.let { return it }
                val item = session.clipboard.items.firstOrNull { it.id == entry.id }
                    ?: return null
                val bitmap = ThumbnailLoader.load(item.imagePath, 96) ?: return null
                return bitmap.asImageBitmap().also { clipboardThumbCache.put(key, it) }
            }

            override fun paste(id: Long) {
                val item = session.clipboard.items.firstOrNull { it.id == id }
                if (item == null) {
                    // 并发淘汰兜底（弹层打开期间历史被裁剪）
                    session.clipboard.onPasteResult?.invoke(false, "该条目已被删除")
                } else {
                    session.clipboard.pasteToPc(item)
                }
            }

            override fun cancelPaste() = session.clipboard.cancelPaste()

            override fun copyTextToPhone(id: Long) {
                val item = session.clipboard.items.firstOrNull { it.id == id } ?: return
                onCopyText(session.clipboard, item)
            }

            override fun saveImageToGallery(id: Long) {
                val item = session.clipboard.items.firstOrNull { it.id == id } ?: return
                onSaveImage(session.clipboard, item)
            }

            override fun delete(id: Long) = session.clipboard.delete(id)

            override fun pin(id: Long) {
                val item = session.clipboard.items.firstOrNull { it.id == id } ?: return
                session.clipboard.pin(item)
            }
        },
        // 文件夹端口（0.36.0）：PC 根快照/列表状态/缩略图/动作/预览
        folder = object : FolderPort {
            override val roots
                get() = session.folder.roots.value
            override val supported
                get() = channel != null && session.peerCaps.value.folder

            override fun listing(rootId: String, path: String): FolderListing? =
                session.folder.listing(rootId, path)

            override fun ensureListing(
                rootId: String,
                path: String,
                startIndex: Int,
                refresh: Boolean,
            ) = session.folder.ensureListing(rootId, path, startIndex, refresh)

            override fun resolveThumb(thumbId: String): ImageBitmap? {
                graph.folderThumbs.revision
                return graph.folderThumbs.resolveThumb(thumbId)
            }

            override fun openOnPc(rootId: String, path: String) =
                session.folder.openOnPc(rootId, path)

            override fun revealOnPc(rootId: String, path: String) =
                session.folder.revealOnPc(rootId, path)

            override fun openFolderOnPc(rootId: String, path: String) =
                session.folder.openFolderOnPc(rootId, path)

            override fun download(rootId: String, path: String) =
                session.folder.download(rootId, path)

            override fun cancelDownload() = session.fileTransfers.cancelTransfer()

            override val download: FolderDownloadInfo?
                get() {
                    val ui = session.fileTransfers.transfer.value ?: return null
                    if (ui.direction != FileTransferUi.Direction.RECEIVE || !ui.busy) {
                        return null
                    }
                    return FolderDownloadInfo(
                        name = ui.fileName,
                        done = ui.bytesDone,
                        total = ui.totalBytes,
                        state = ui.state.name,
                    )
                }

            override fun requestPreview(rootId: String, path: String, kind: Int) =
                session.folder.requestPreview(rootId, path, kind)

            override fun cancelPreview() = session.folder.cancelPreview()

            override val preview get() = session.folder.preview.value
        },
        // 磁贴板端口（0.42.0）：板快照/图标缓存/动作回发
        tile = object : TileBoardPort {
            override val boards get() = session.tile.boards
            override val defaultBoardId get() = session.tile.defaultBoardId
            override val syncing get() = session.tile.syncing
            override val supported
                get() = channel != null && session.peerCaps.value.tiles

            override fun state(boardId: String, tileId: Int): TileLiveStateView? =
                null // 0.43 动态状态接入点（v1 静态板）

            override fun resolveIcon(iconId: String): ImageBitmap? {
                graph.tileIcons.revision
                return graph.tileIcons.resolveIcon(iconId)
            }

            override fun sendAction(boardId: String, tileId: Int) {
                channel.send(InputEvent.TileAction(boardId, tileId))
            }
        },
    )
    if (editorVisible) {
        HotkeyEditorDialog(
            initial = editorTarget,
            onDismiss = { editorVisible = false },
            onSave = { label, steps ->
                settings.upsertCustomHotkey(
                    CustomHotkey(
                        id = editorTarget?.id ?: System.currentTimeMillis(),
                        label = label,
                        steps = steps,
                    )
                )
                editorVisible = false
            },
            onDelete = editorTarget?.let { target ->
                {
                    settings.deleteCustomHotkey(target.id)
                    editorVisible = false
                }
            },
        )
    }
    if (schemeSheetVisible) {
        SchemeManagementSheet(
            schemes = settings.schemeLibrary.schemes,
            activeId = settings.schemeLibrary.activeSchemeId,
            editing = editing,
            onSelect = {
                settings.schemeLibrary.selectScheme(it)
                onDismissSchemeSheet()
            },
            onRename = { id, name -> settings.schemeLibrary.renameScheme(id, name) },
            onDelete = { settings.schemeLibrary.deleteScheme(it) },
            onAdd = { name, orientation, copyCurrent ->
                val base = if (copyCurrent) {
                    settings.schemeLibrary.activeScheme.copy(name = name, orientation = orientation)
                } else {
                    DefaultSchemes.blankTemplate(id = 0L, name = name, orientation = orientation)
                }
                settings.schemeLibrary.addScheme(base)
            },
            onDismiss = onDismissSchemeSheet,
        )
    }
}