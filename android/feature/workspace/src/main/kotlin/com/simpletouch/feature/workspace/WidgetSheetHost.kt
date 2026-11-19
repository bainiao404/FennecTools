package com.simpletouch.feature.workspace

import android.net.Uri
import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.ImageBitmap
import com.simpletouch.protocol.Capabilities
import com.simpletouch.protocol.CustomHotkey

/**
 * 编辑态组件弹层统一状态（0.18.0）：单 sealed 状态承载六种弹层——替代旧六个独立
 * 状态变量 + 六个 SheetRequest data class。[editingId]=null 表示 picker 新建流程
 * （仅配置类弹层），否则为编辑既有组件 id。
 */
internal sealed interface WidgetSheet {
    /** 配置类弹层：[editingId]=null 表示 picker 新建流程。子类名避让配置类名（防嵌套遮蔽）。 */
    data class Knob(val editingId: Long?, val config: KnobConfig) : WidgetSheet
    data class Wheel(val editingId: Long?, val config: WheelConfig) : WidgetSheet
    data class Joystick(val editingId: Long?, val config: JoystickConfig) : WidgetSheet
    data class Sound(val editingId: Long, val initialSound: String?, val initialVolume: Float?) : WidgetSheet
    data class Icon(val editingId: Long, val initialIcon: String?) : WidgetSheet
    data class Vibe(val editingId: Long, val initialVibe: String?, val initialIntensity: Float?) : WidgetSheet
}

/**
 * 编辑态弹层挂载宿主（0.18.0 自 WorkspaceScreen 抽出）：按 [sheet] 类型挂载对应弹层，
 * onConfirm 统一回写草稿（新建流程走 [WidgetFactory]、编辑流程走 withXxxConfig/
 * withSound 等定点操作）后关闭弹层。反馈三弹层仍工作在字符串标识域（0.18.0 模型为
 * ResourceRef，边界处转换；P3 收敛后随 Port 接口一并类型化）。
 */
@Composable
internal fun WidgetSheetHost(
    sheet: WidgetSheet?,
    caps: Capabilities,
    customHotkeys: List<CustomHotkey>,
    // 音效弹层数据（app 层 SoundEffectPlayer 装配）
    sounds: List<ResourceItem>,
    globalSoundVolume: Float,
    onPreviewSound: (String, Float?) -> Unit,
    onDeleteSound: (String) -> Unit,
    onImportSound: ((Uri) -> String?)?,
    // 图标弹层数据（app 层 IconStore 装配）
    icons: List<ResourceItem>,
    resolveCustomIcon: ((String) -> ImageBitmap?)?,
    onDeleteIcon: (String) -> Unit,
    onImportIcon: ((Uri) -> String?)?,
    // 震动弹层数据（app 层 VibrationPlayer 装配）
    patterns: List<ResourceItem>,
    globalVibeIntensity: Float,
    supportsAmplitudeControl: Boolean,
    onPreviewVibration: (String, Float?) -> Unit,
    onPreviewVibeDraft: (List<VibeSegment>, Float) -> Unit,
    onDeleteVibe: (String) -> Unit,
    onSaveVibe: (String, List<VibeSegment>) -> String?,
    // 草稿回写与关闭（scheme=当前草稿快照，重组时更新）
    scheme: LayoutScheme,
    onDraftChange: (LayoutScheme) -> Unit,
    onDismiss: () -> Unit,
) {
    when (sheet) {
        is WidgetSheet.Knob -> KnobConfigSheet(
            initial = sheet.config,
            caps = caps,
            customHotkeys = customHotkeys,
            isCreate = sheet.editingId == null,
            onConfirm = { config ->
                val target = sheet.editingId
                if (target == null) {
                    // 新建旋钮：id=创建时分配（方案内唯一、无外部语义，去重不塌缩）
                    onDraftChange(scheme.withAddedWidget(WidgetFactory.knob(scheme.widgets, config)))
                } else {
                    onDraftChange(scheme.withKnobConfig(target, config))
                }
                onDismiss()
            },
            onDismiss = onDismiss,
        )

        is WidgetSheet.Wheel -> WheelConfigSheet(
            initial = sheet.config,
            caps = caps,
            customHotkeys = customHotkeys,
            isCreate = sheet.editingId == null,
            onConfirm = { config ->
                val target = sheet.editingId
                if (target == null) {
                    // 新建滚轮：默认尺寸=纵向长条（横向由宽/高滑杆自行调整）
                    onDraftChange(scheme.withAddedWidget(WidgetFactory.wheel(scheme.widgets, config)))
                } else {
                    onDraftChange(scheme.withWheelConfig(target, config))
                }
                onDismiss()
            },
            onDismiss = onDismiss,
        )

        is WidgetSheet.Joystick -> JoystickConfigSheet(
            initial = sheet.config,
            isCreate = sheet.editingId == null,
            onConfirm = { config ->
                val target = sheet.editingId
                if (target == null) {
                    // 新建摇杆：默认尺寸=近似方形圆盘（宽/高滑杆自行调整）
                    onDraftChange(scheme.withAddedWidget(WidgetFactory.joystick(scheme.widgets, config)))
                } else {
                    onDraftChange(scheme.withJoystickConfig(target, config))
                }
                onDismiss()
            },
            onDismiss = onDismiss,
        )

        is WidgetSheet.Sound -> SoundPickSheet(
            request = SoundSheetRequest(sheet.editingId, sheet.initialSound, sheet.initialVolume),
            sounds = sounds,
            globalVolume = globalSoundVolume,
            onPreview = onPreviewSound,
            onDelete = onDeleteSound,
            onImport = onImportSound,
            onSave = { sound, volume ->
                onDraftChange(scheme.withSound(sheet.editingId, ResourceRef.parse(sound), volume))
            },
            onDismiss = onDismiss,
        )

        is WidgetSheet.Icon -> IconPickSheet(
            request = IconSheetRequest(sheet.editingId, sheet.initialIcon),
            icons = icons,
            resolveCustom = resolveCustomIcon,
            onDelete = onDeleteIcon,
            onImport = onImportIcon,
            onSave = { icon ->
                onDraftChange(scheme.withIcon(sheet.editingId, ResourceRef.parse(icon)))
            },
            onDismiss = onDismiss,
        )

        is WidgetSheet.Vibe -> VibePickSheet(
            request = VibeSheetRequest(sheet.editingId, sheet.initialVibe, sheet.initialIntensity),
            patterns = patterns,
            globalIntensity = globalVibeIntensity,
            supportsAmplitudeControl = supportsAmplitudeControl,
            onPreview = onPreviewVibration,
            onPreviewDraft = onPreviewVibeDraft,
            onDelete = onDeleteVibe,
            onSaveCustom = onSaveVibe,
            onSave = { vibe, intensity ->
                onDraftChange(scheme.withVibration(sheet.editingId, ResourceRef.parse(vibe), intensity))
            },
            onDismiss = onDismiss,
        )

        null -> Unit
    }
}
