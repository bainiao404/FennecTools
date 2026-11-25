package com.simpletouch.feature.workspace

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * 方案组件操作单测（纯 JVM）：宽/高独立配置（0.10.1）、移动钳制、形状/增删、
 * 配置/反馈/图标通道独立（0.12.0–0.17.0 语义在 0.18.0 sealed 模型下的等价回归）；
 * 0.27.0 多页化——操作本体按 CanvasPage 回归 + 方案级 pageIndex 路由/增删页新增段。
 */
class SchemeOpsTest {

    private fun presetAction(id: Long, presetId: Int = 1) = Action(
        id = id,
        rect = LayoutRect(0.2f, 0.2f, 0.2f, 0.2f),
        trigger = HotkeyBinding.Preset(presetId),
    )

    // 0.27.0 多页化：组件操作本体下沉 CanvasPage——本文件按页级操作回归（方案级
    // pageIndex 路由与增删页见文末新增段）
    private fun page() = CanvasPage(
        touchpad = LayoutRect(0f, 0.55f, 1f, 0.45f),
        widgets = listOf(presetAction(1L)),
    )

    // ---------- resizeWidget 宽高独立 ----------

    @Test
    fun `resizeWidget 只改宽时高保持不变`() {
        val resized = page().resizeWidget(1L, newW = 0.3f, newH = null)
        val w = resized.findWidget(1L)!!
        assertEquals(0.3f, w.rect.w, 1e-4f)
        assertEquals(0.2f, w.rect.h, 1e-4f)
    }

    @Test
    fun `resizeWidget 只改高时宽保持不变`() {
        val resized = page().resizeWidget(1L, newW = null, newH = 0.35f)
        val w = resized.findWidget(1L)!!
        assertEquals(0.2f, w.rect.w, 1e-4f)
        assertEquals(0.35f, w.rect.h, 1e-4f)
    }

    @Test
    fun `resizeWidget 宽高同时改且位置不动`() {
        val resized = page().resizeWidget(1L, newW = 0.25f, newH = 0.3f)
        val w = resized.findWidget(1L)!!
        assertEquals(0.25f, w.rect.w, 1e-4f)
        assertEquals(0.3f, w.rect.h, 1e-4f)
        assertEquals(0.2f, w.rect.x, 1e-4f)
        assertEquals(0.2f, w.rect.y, 1e-4f)
    }

    @Test
    fun `resizeWidget 组件宽高钳到上下限`() {
        val over = page().resizeWidget(1L, newW = 0.9f, newH = 0.01f)
        val w = over.findWidget(1L)!!
        assertEquals(WorkspaceGeometry.WIDGET_MAX, w.rect.w, 1e-4f)
        assertEquals(WorkspaceGeometry.WIDGET_MIN, w.rect.h, 1e-4f)
    }

    @Test
    fun `resizeWidget 触摸板宽高独立且各用各自范围钳制`() {
        val t = page().resizeWidget(WorkspaceGeometry.TOUCHPAD_WIDGET_ID, newW = 0.2f, newH = 0.05f).touchpad
        assertEquals(WorkspaceGeometry.TOUCHPAD_MIN_W, t.w, 1e-4f)
        assertEquals(WorkspaceGeometry.TOUCHPAD_MIN_H, t.h, 1e-4f)
        val full = page().resizeWidget(WorkspaceGeometry.TOUCHPAD_WIDGET_ID, newW = 1f, newH = 1f).touchpad
        assertEquals(1f, full.w, 1e-4f)
        assertEquals(1f, full.h, 1e-4f)
    }

    // ---------- 其他操作回归 ----------

    @Test
    fun `moveWidget 越界收回画布内`() {
        val moved = page().moveWidget(1L, 0.9f, 0.9f).findWidget(1L)!!
        assertTrue(moved.rect.x + moved.rect.w <= 1f)
        assertTrue(moved.rect.y + moved.rect.h <= 1f)
    }

    @Test
    fun `withoutWidget 与 withAddedWidget 对称`() {
        val added = page().withAddedWidget(presetAction(2L, presetId = 9))
        assertEquals(2, added.widgets.size)
        assertEquals(1, added.withoutWidget(2L).widgets.size)
    }

    @Test
    fun `withShape 只对 Action 生效`() {
        val mixed = page().copy(
            widgets = page().widgets + listOf(
                Knob(id = 2L, rect = LayoutRect(0.5f, 0.3f, 0.2f, 0.2f)),
            ),
        )
        val updated = mixed.withShape(1L, ButtonShape.RECT).withShape(2L, ButtonShape.RECT)
        assertEquals(ButtonShape.RECT, (updated.findWidget(1L) as Action).shape)
        assertEquals(ButtonShape.PILL, (updated.findWidget(2L) as Knob).shape)
    }

    // ---------- withTrigger 换绑（0.19.0 统一属性面板） ----------

    @Test
    fun `withTrigger 更换预置绑定`() {
        val updated = page().withTrigger(1L, HotkeyBinding.Preset(0x0003))
        assertEquals(HotkeyBinding.Preset(0x0003), (updated.findWidget(1L) as Action).trigger)
    }

    @Test
    fun `withTrigger 换绑为自定义键`() {
        val updated = page().withTrigger(1L, HotkeyBinding.Custom(7L))
        assertEquals(HotkeyBinding.Custom(7L), (updated.findWidget(1L) as Action).trigger)
    }

    @Test
    fun `withTrigger 位置与尺寸保持`() {
        val updated = page().withTrigger(1L, HotkeyBinding.Preset(0x0005))
        val w = updated.findWidget(1L)!!
        assertEquals(0.2f, w.rect.x, 1e-4f)
        assertEquals(0.2f, w.rect.y, 1e-4f)
        assertEquals(0.2f, w.rect.w, 1e-4f)
    }

    @Test
    fun `withTrigger 对文本组件无操作（不转换）`() {
        val text = Action(id = 5L, rect = LayoutRect(0.1f, 0.1f, 0.1f, 0.1f), trigger = null)
        val s = page().copy(widgets = listOf(text))
        val updated = s.withTrigger(5L, HotkeyBinding.Preset(1))
        assertNull((updated.findWidget(5L) as Action).trigger)
    }

    @Test
    fun `withTrigger 对手势组件无操作`() {
        val s = page().copy(
            widgets = page().widgets + listOf(
                Knob(id = 2L, rect = LayoutRect(0.5f, 0.3f, 0.2f, 0.2f)),
            ),
        )
        val updated = s.withTrigger(2L, HotkeyBinding.Preset(1))
        assertTrue(updated.findWidget(2L) is Knob)
    }

    @Test
    fun `withTrigger 对不存在的 id 无操作`() {
        val unchanged = page().withTrigger(99L, HotkeyBinding.Preset(9))
        assertEquals(HotkeyBinding.Preset(1), (unchanged.findWidget(1L) as Action).trigger)
    }

    // ---------- withKnobConfig（0.12.0） ----------

    private fun knobPage() = CanvasPage(
        touchpad = LayoutRect(0f, 0.55f, 1f, 0.45f),
        widgets = listOf(
            presetAction(1L),
            Knob(id = 2L, rect = LayoutRect(0.4f, 0.3f, 0.2f, 0.2f), config = KnobConfig.DEFAULT),
        ),
    )

    @Test
    fun `withKnobConfig 更新指定旋钮且不影响其他组件`() {
        val updated = knobPage().withKnobConfig(
            2L,
            KnobConfig(stepDegrees = 45, cw = null, ccw = HotkeyBinding.Preset(0x0003)),
        )
        val knob = updated.findWidget(2L) as Knob
        assertEquals(45, knob.config.stepDegrees)
        assertEquals(null, knob.config.cw)
        assertEquals(0x0003, (knob.config.ccw as HotkeyBinding.Preset).presetId)
        // 其他组件与旋钮位置不动
        assertEquals(0.2f, updated.findWidget(1L)!!.rect.x, 1e-4f)
        assertEquals(0.4f, knob.rect.x, 1e-4f)
    }

    @Test
    fun `withKnobConfig 灵敏度钳制到合法域`() {
        val updated = knobPage().withKnobConfig(2L, KnobConfig(stepDegrees = 180))
        assertEquals(KnobConfig.STEP_MAX_DEGREES, (updated.findWidget(2L) as Knob).config.stepDegrees)
    }

    @Test
    fun `withKnobConfig 对非旋钮 id 无操作`() {
        val unchanged = knobPage().withKnobConfig(1L, KnobConfig(stepDegrees = 90))
        assertTrue(unchanged.findWidget(1L) is Action)
    }

    // ---------- withWheelConfig（0.13.0） ----------

    private fun wheelPage() = CanvasPage(
        touchpad = LayoutRect(0f, 0.55f, 1f, 0.45f),
        widgets = listOf(
            presetAction(1L),
            Wheel(id = 3L, rect = LayoutRect(0.4f, 0.1f, 0.1f, 0.3f), config = WheelConfig.DEFAULT),
        ),
    )

    @Test
    fun `withWheelConfig 更新指定滚轮且不影响其他组件`() {
        val updated = wheelPage().withWheelConfig(
            3L,
            WheelConfig(orientation = WheelOrientation.HORIZONTAL, stepDp = 64, positive = null),
        )
        val wheel = updated.findWidget(3L) as Wheel
        assertEquals(WheelOrientation.HORIZONTAL, wheel.config.orientation)
        assertEquals(64, wheel.config.stepDp)
        assertEquals(null, wheel.config.positive)
        assertEquals(WheelConfig.DEFAULT.negative, wheel.config.negative)
        // 其他组件与滚轮位置不动
        assertEquals(0.2f, updated.findWidget(1L)!!.rect.x, 1e-4f)
        assertEquals(0.4f, wheel.rect.x, 1e-4f)
    }

    @Test
    fun `withWheelConfig 灵敏度与朝向钳制到合法域`() {
        val updated = wheelPage().withWheelConfig(3L, WheelConfig(stepDp = 500, orientation = "bogus"))
        val config = (updated.findWidget(3L) as Wheel).config
        assertEquals(WheelConfig.STEP_MAX_DP, config.stepDp)
        assertEquals(WheelOrientation.VERTICAL, config.orientation)
    }

    @Test
    fun `withWheelConfig 对非滚轮 id 无操作`() {
        val unchanged = wheelPage().withWheelConfig(1L, WheelConfig(stepDp = 96))
        assertTrue(unchanged.findWidget(1L) is Action)
    }

    // ---------- withSound 触发音效（0.15.0 语义） ----------

    @Test
    fun `withSound 设置预置组件内置音效`() {
        val updated = page().withSound(1L, ResourceRef.Builtin("ding"))
        assertEquals(ResourceRef.Builtin("ding"), (updated.findWidget(1L) as Action).feedback.sound)
    }

    @Test
    fun `withSound 设置自定义音效`() {
        val updated = page().withSound(1L, ResourceRef.File("my_tone.mp3"))
        assertEquals(ResourceRef.File("my_tone.mp3"), (updated.findWidget(1L) as Action).feedback.sound)
    }

    @Test
    fun `withSound null 清除音效`() {
        val withSound = page().withSound(1L, ResourceRef.Builtin("ding"))
        assertNull((withSound.withSound(1L, null).findWidget(1L) as Action).feedback.sound)
    }

    @Test
    fun `withSound 音量回写且钳制到0到1`() {
        val normal = (page().withSound(1L, ResourceRef.Builtin("ding"), 0.4f).findWidget(1L) as Action).feedback
        assertEquals(0.4f, normal.soundGain!!, 1e-4f)
        // 0.15.4：组件音量超界钳制（null=跟随全局）
        val high = (page().withSound(1L, ResourceRef.Builtin("ding"), 1.5f).findWidget(1L) as Action).feedback
        assertEquals(1f, high.soundGain!!, 1e-4f)
        val low = (page().withSound(1L, ResourceRef.Builtin("ding"), -0.2f).findWidget(1L) as Action).feedback
        assertEquals(0f, low.soundGain!!, 1e-4f)
        assertNull((page().withSound(1L, ResourceRef.Builtin("ding")).findWidget(1L) as Action).feedback.soundGain)
    }

    @Test
    fun `withSound 对旋钮滚轮生效_摇杆文本不生效`() {
        val mixed = page().copy(
            widgets = page().widgets + listOf(
                Knob(id = 2L, rect = LayoutRect(0.5f, 0.3f, 0.2f, 0.2f)),
                Wheel(id = 3L, rect = LayoutRect(0.6f, 0.3f, 0.2f, 0.2f)),
                Joystick(id = 4L, rect = LayoutRect(0.7f, 0.3f, 0.2f, 0.2f)),
                Action(id = 5L, rect = LayoutRect(0.8f, 0.3f, 0.2f, 0.2f), trigger = null),
            ),
        )
        val updated = mixed.withSound(2L, ResourceRef.Builtin("ding"))
            .withSound(3L, ResourceRef.Builtin("ding"))
            .withSound(4L, ResourceRef.Builtin("ding"))
            .withSound(5L, ResourceRef.Builtin("ding"))
        // 0.15.2 起 knob/wheel 手势触发支持音效（单事件一次）；joystick（按住式）/text 不播
        assertEquals(ResourceRef.Builtin("ding"), (updated.findWidget(2L) as Knob).feedback.sound)
        assertEquals(ResourceRef.Builtin("ding"), (updated.findWidget(3L) as Wheel).feedback.sound)
        assertNull((updated.findWidget(4L) as Joystick).feedbackOrNull)
        assertNull((updated.findWidget(5L) as Action).feedback.sound)
    }

    @Test
    fun `withSound 对不存在的 id 无操作`() {
        val unchanged = page().withSound(99L, ResourceRef.Builtin("ding"))
        assertNull((unchanged.findWidget(1L) as Action).feedback.sound)
    }

    // ---------- withIcon 自定义图标（0.16.0 语义） ----------

    @Test
    fun `withIcon 设置点按组件内置图标`() {
        val updated = page().withIcon(1L, ResourceRef.Builtin("volume_up"))
        assertEquals(ResourceRef.Builtin("volume_up"), (updated.findWidget(1L) as Action).icon)
    }

    @Test
    fun `withIcon 设置自定义图片`() {
        val updated = page().withIcon(1L, ResourceRef.File("icon.png"))
        assertEquals(ResourceRef.File("icon.png"), (updated.findWidget(1L) as Action).icon)
    }

    @Test
    fun `withIcon null 清除图标回文字标签`() {
        val withIcon = page().withIcon(1L, ResourceRef.Builtin("star"))
        assertNull((withIcon.withIcon(1L, null).findWidget(1L) as Action).icon)
    }

    @Test
    fun `withIcon 对文本生效_旋钮滚轮摇杆不生效`() {
        val mixed = page().copy(
            widgets = page().widgets + listOf(
                Knob(id = 2L, rect = LayoutRect(0.5f, 0.3f, 0.2f, 0.2f)),
                Wheel(id = 3L, rect = LayoutRect(0.6f, 0.3f, 0.2f, 0.2f)),
                Joystick(id = 4L, rect = LayoutRect(0.7f, 0.3f, 0.2f, 0.2f)),
                Action(id = 5L, rect = LayoutRect(0.8f, 0.3f, 0.2f, 0.2f), trigger = null),
            ),
        )
        val updated = mixed.withIcon(1L, ResourceRef.Builtin("star"))
            .withIcon(2L, ResourceRef.Builtin("star"))
            .withIcon(3L, ResourceRef.Builtin("star"))
            .withIcon(4L, ResourceRef.Builtin("star"))
            .withIcon(5L, ResourceRef.Builtin("star"))
        // 0.16.0 组件域：点按语义组件（含文本）；手势组件专属视觉不参与
        assertEquals(ResourceRef.Builtin("star"), (updated.findWidget(1L) as Action).icon)
        assertNull((updated.findWidget(2L) as Knob).iconOrNull())
        assertEquals(ResourceRef.Builtin("star"), (updated.findWidget(5L) as Action).icon)
    }

    @Test
    fun `withIcon 对不存在的 id 无操作`() {
        val unchanged = page().withIcon(99L, ResourceRef.Builtin("star"))
        assertNull((unchanged.findWidget(1L) as Action).icon)
    }

    @Test
    fun `withIcon 与 sound 互不干扰`() {
        val updated = page()
            .withSound(1L, ResourceRef.Builtin("ding"))
            .withIcon(1L, ResourceRef.Builtin("star"))
        val action = updated.findWidget(1L) as Action
        assertEquals(ResourceRef.Builtin("ding"), action.feedback.sound)
        assertEquals(ResourceRef.Builtin("star"), action.icon)
    }

    // ---------- withVibration 触发震动（0.17.0 语义） ----------

    @Test
    fun `withVibration 设置预置组件震动模式`() {
        val updated = page().withVibration(1L, ResourceRef.Builtin("click"))
        assertEquals(ResourceRef.Builtin("click"), (updated.findWidget(1L) as Action).feedback.vibration)
    }

    @Test
    fun `withVibration 设置自定义震动模式`() {
        val updated = page().withVibration(1L, ResourceRef.File("我的震动"))
        assertEquals(ResourceRef.File("我的震动"), (updated.findWidget(1L) as Action).feedback.vibration)
    }

    @Test
    fun `withVibration null 清除震动`() {
        val withVibe = page().withVibration(1L, ResourceRef.Builtin("click"))
        assertNull((withVibe.withVibration(1L, null).findWidget(1L) as Action).feedback.vibration)
    }

    @Test
    fun `withVibration 强度回写且钳制到0到1`() {
        val normal = (page().withVibration(1L, ResourceRef.Builtin("click"), 0.4f).findWidget(1L) as Action).feedback
        assertEquals(0.4f, normal.vibeGain!!, 1e-4f)
        // 组件强度超界钳制（null=跟随全局）
        val high = (page().withVibration(1L, ResourceRef.Builtin("click"), 1.5f).findWidget(1L) as Action).feedback
        assertEquals(1f, high.vibeGain!!, 1e-4f)
        val low = (page().withVibration(1L, ResourceRef.Builtin("click"), -0.2f).findWidget(1L) as Action).feedback
        assertEquals(0f, low.vibeGain!!, 1e-4f)
        assertNull((page().withVibration(1L, ResourceRef.Builtin("click")).findWidget(1L) as Action).feedback.vibeGain)
    }

    @Test
    fun `withVibration 对旋钮滚轮生效_摇杆文本不生效`() {
        val mixed = page().copy(
            widgets = page().widgets + listOf(
                Knob(id = 2L, rect = LayoutRect(0.5f, 0.3f, 0.2f, 0.2f)),
                Wheel(id = 3L, rect = LayoutRect(0.6f, 0.3f, 0.2f, 0.2f)),
                Joystick(id = 4L, rect = LayoutRect(0.7f, 0.3f, 0.2f, 0.2f)),
                Action(id = 5L, rect = LayoutRect(0.8f, 0.3f, 0.2f, 0.2f), trigger = null),
            ),
        )
        val updated = mixed.withVibration(2L, ResourceRef.Builtin("click"))
            .withVibration(3L, ResourceRef.Builtin("click"))
            .withVibration(4L, ResourceRef.Builtin("click"))
            .withVibration(5L, ResourceRef.Builtin("click"))
        // 与音效域一致：knob/wheel 手势触发支持震动（单事件一次）；joystick（按住式）/text 不震
        assertEquals(ResourceRef.Builtin("click"), (updated.findWidget(2L) as Knob).feedback.vibration)
        assertEquals(ResourceRef.Builtin("click"), (updated.findWidget(3L) as Wheel).feedback.vibration)
        assertNull((updated.findWidget(4L) as Joystick).feedbackOrNull)
        assertNull((updated.findWidget(5L) as Action).feedback.vibration)
    }

    @Test
    fun `withVibration 与音效图标通道互不干扰`() {
        // 三反馈通道独立：改震动不动 sound/icon，反之亦然
        val updated = page()
            .withSound(1L, ResourceRef.Builtin("ding"))
            .withIcon(1L, ResourceRef.Builtin("star"))
            .withVibration(1L, ResourceRef.Builtin("click"))
        val action = updated.findWidget(1L) as Action
        assertEquals(ResourceRef.Builtin("ding"), action.feedback.sound)
        assertEquals(ResourceRef.Builtin("star"), action.icon)
        assertEquals(ResourceRef.Builtin("click"), action.feedback.vibration)
    }

    @Test
    fun `VibeSegment normalized 钳制时长与振幅_停顿判定`() {
        assertEquals(VibeSegment(10, 0), VibeSegment(1, 0).normalized())
        assertEquals(VibeSegment(1000, 255), VibeSegment(5000, 999).normalized())
        assertTrue(VibeSegment(100, 0).isPause)
        assertTrue(!VibeSegment(100, 1).isPause)
    }

    @Test
    fun `widgetTag 与 0_17_0 标签值保持一致`() {
        assertEquals("workspace_btn_preset_1", widgetTag(presetAction(1L)))
        assertEquals("workspace_btn_text_1", widgetTag(Action(id = 5L, rect = LayoutRect(0f, 0f, 0.1f, 0.1f))))
        assertEquals("workspace_btn_custom_7", widgetTag(Action(id = 5L, rect = LayoutRect(0f, 0f, 0.1f, 0.1f), trigger = HotkeyBinding.Custom(7L))))
        assertEquals("workspace_btn_knob_9", widgetTag(Knob(id = 9L, rect = LayoutRect(0f, 0f, 0.1f, 0.1f))))
        assertEquals("workspace_btn_wheel_11", widgetTag(Wheel(id = 11L, rect = LayoutRect(0f, 0f, 0.1f, 0.1f))))
        assertEquals("workspace_btn_joystick_12", widgetTag(Joystick(id = 12L, rect = LayoutRect(0f, 0f, 0.1f, 0.1f))))
    }

    // ---------- withTaskbarConfig（0.25.0） ----------

    private fun taskbarPage() = CanvasPage(
        touchpad = LayoutRect(0f, 0.55f, 1f, 0.45f),
        widgets = listOf(
            presetAction(1L),
            Taskbar(id = 2L, rect = LayoutRect(0.14f, 0.8f, 0.72f, 0.12f)),
        ),
    )

    @Test
    fun `withTaskbarConfig 更新图标大小与堆叠开关且不影响其他组件`() {
        val updated = taskbarPage().withTaskbarConfig(
            2L,
            TaskbarConfig(iconSizeDp = 56, stack = false),
        )
        val taskbar = updated.findWidget(2L) as Taskbar
        assertEquals(56, taskbar.config.iconSizeDp)
        assertFalse(taskbar.config.stack)
        assertEquals(0.2f, updated.findWidget(1L)!!.rect.x, 1e-4f)
    }

    @Test
    fun `withTaskbarConfig 图标大小钳制到合法域`() {
        val updated = taskbarPage().withTaskbarConfig(2L, TaskbarConfig(iconSizeDp = 200))
        assertEquals(TaskbarConfig.ICON_SIZE_MAX_DP, (updated.findWidget(2L) as Taskbar).config.iconSizeDp)
        val under = taskbarPage().withTaskbarConfig(2L, TaskbarConfig(iconSizeDp = 1))
        assertEquals(TaskbarConfig.ICON_SIZE_MIN_DP, (under.findWidget(2L) as Taskbar).config.iconSizeDp)
    }

    @Test
    fun `withTaskbarConfig 对非任务栏 id 无操作`() {
        val unchanged = taskbarPage().withTaskbarConfig(1L, TaskbarConfig(iconSizeDp = 64, stack = false))
        assertTrue(unchanged.findWidget(1L) is Action)
    }

    // ---------- 剪贴板组件（0.35.0） ----------

    private fun clipboardPage() = CanvasPage(
        touchpad = LayoutRect(0f, 0.55f, 1f, 0.45f),
        widgets = listOf(
            presetAction(1L),
            Clipboard(id = 2L, rect = LayoutRect(0.14f, 0.36f, 0.34f, 0.12f)),
        ),
    )

    @Test
    fun `withClipboardConfig 更新点按行为且不影响其他组件`() {
        val updated = clipboardPage().withClipboardConfig(
            2L,
            ClipboardConfig(ClipboardConfig.TAP_PASTE_LATEST),
        )
        assertEquals(
            ClipboardConfig.TAP_PASTE_LATEST,
            (updated.findWidget(2L) as Clipboard).config.tapAction,
        )
        assertEquals(0.2f, updated.findWidget(1L)!!.rect.x, 1e-4f)
    }

    @Test
    fun `withClipboardConfig 未知值归一化回默认`() {
        val updated = clipboardPage().withClipboardConfig(2L, ClipboardConfig("bogus"))
        assertEquals(
            ClipboardConfig.TAP_OPEN_SHEET,
            (updated.findWidget(2L) as Clipboard).config.tapAction,
        )
    }

    @Test
    fun `withClipboardConfig 对非剪贴板 id 无操作`() {
        val unchanged = clipboardPage().withClipboardConfig(
            1L,
            ClipboardConfig(ClipboardConfig.TAP_PASTE_LATEST),
        )
        assertTrue(unchanged.findWidget(1L) is Action)
    }

    @Test
    fun `withShape 对剪贴板生效`() {
        val updated = clipboardPage().withShape(2L, ButtonShape.RECT)
        assertEquals(ButtonShape.RECT, (updated.findWidget(2L) as Clipboard).shape)
    }

    @Test
    fun `widgetTag 剪贴板含类型与组件id`() {
        val clipboard = (clipboardPage().findWidget(2L) as Clipboard)
        assertEquals("workspace_btn_clipboard_2", widgetTag(clipboard))
    }

    @Test
    fun `withFeedback 对剪贴板无操作（v1 无反馈域）`() {
        val updated = clipboardPage().withFeedback(2L) {
            it.copy(sound = ResourceRef.Builtin("ding"))
        }
        assertTrue(updated.findWidget(2L) is Clipboard)
        assertNull(updated.findWidget(2L)!!.feedbackOrNull)
    }

    // ---------- 方案级 pageIndex 路由与页操作（0.27.0） ----------

    private fun multiPageScheme(): LayoutScheme = LayoutScheme(
        id = 10L, name = "t", orientation = SchemeOrientation.LANDSCAPE,
        pages = listOf(
            CanvasPage(touchpad = LayoutRect(0f, 0.55f, 1f, 0.45f), widgets = listOf(presetAction(1L))),
            CanvasPage(touchpad = LayoutRect(0f, 0f, 0.5f, 1f), widgets = listOf(presetAction(2L, presetId = 9))),
        ),
    )

    @Test
    fun `方案级操作按 pageIndex 路由到对应页`() {
        val updated = multiPageScheme().moveWidget(1, 2L, 0.1f, 0.1f)
        assertEquals(0.3f, (updated.findWidget(2L) as Action).rect.x, 1e-4f)
        // 第 0 页组件不动
        assertEquals(0.2f, (updated.findWidget(1L) as Action).rect.x, 1e-4f)
    }

    @Test
    fun `方案级操作 pageIndex 越界返回原方案`() {
        val s = multiPageScheme()
        assertEquals(s, s.moveWidget(9, 1L, 0.1f, 0.1f))
        assertEquals(s, s.withoutWidget(9, 1L))
    }

    @Test
    fun `findWidget 跨页查找与 indexOfWidget`() {
        val s = multiPageScheme()
        assertEquals(9L, (s.findWidget(2L) as Action).trigger?.dedupKey?.second)
        assertEquals(1, s.indexOfWidget(2L))
        assertEquals(-1, s.indexOfWidget(99L))
    }

    @Test
    fun `withPageAdded 在指定页后插入并复制其触摸板`() {
        val s = multiPageScheme().withPageAdded(0)
        assertEquals(3, s.pages.size)
        assertEquals(LayoutRect(0f, 0.55f, 1f, 0.45f), s.pages[1].touchpad)
        assertTrue(s.pages[1].widgets.isEmpty())
    }

    @Test
    fun `withPageAdded 到页数上限返回原方案`() {
        var s = multiPageScheme()
        repeat(WorkspaceGeometry.MAX_PAGES - s.pages.size) { s = s.withPageAdded(s.pages.size - 1) }
        assertEquals(WorkspaceGeometry.MAX_PAGES, s.pages.size)
        assertEquals(s, s.withPageAdded(s.pages.size - 1))
    }

    @Test
    fun `withPageRemoved 删除指定页且仅剩一页时拒绝`() {
        val s = multiPageScheme().withPageRemoved(0)
        assertEquals(1, s.pages.size)
        // 剩下的页是原第 1 页（音量键 9）
        assertEquals(9L, (s.pages[0].widgets[0] as Action).trigger?.dedupKey?.second)
        // 仅剩一页再删=原样返回
        assertEquals(s.pages, s.withPageRemoved(0).pages)
    }

    @Test
    fun `withPageRemoved 下标越界返回原方案`() {
        val s = multiPageScheme()
        assertEquals(s, s.withPageRemoved(-1))
        assertEquals(s, s.withPageRemoved(9))
    }
}

/** Knob/Wheel 无 icon 字段——经 feedbackOrNull 域查询断言「图标域不参与」。 */
private fun CanvasWidget.iconOrNull(): ResourceRef? = when (this) {
    is Action -> icon
    else -> null
}
