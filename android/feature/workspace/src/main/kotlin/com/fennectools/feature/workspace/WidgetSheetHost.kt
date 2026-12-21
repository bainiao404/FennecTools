package com.fennectools.feature.workspace

import com.fennectools.core.workspace.*

import androidx.compose.runtime.Composable
import com.fennectools.core.protocol.Capabilities
import com.fennectools.core.protocol.CustomHotkey

/**
 * 编辑态组件弹层统一状态（0.18.0 六变体；0.19.0 收敛单变体）：统一属性面板
 * [WidgetPropertySheet]——先放置后配置的创建流与编辑既有组件共用同一入口
 * （[Property.widgetId] 指向被编辑组件；属性面板实时回写草稿，无确认制）。
 */
internal sealed interface WidgetSheet {
    /** 统一属性面板（0.19.0）：[widgetId]=被编辑组件 id。 */
    data class Property(val widgetId: Long) : WidgetSheet
}

/**
 * 编辑态弹层挂载宿主（0.18.0 自 WorkspaceScreen 抽出）：挂载 [sheet] 指向组件的
 * 统一属性面板。组件已不存在（编辑中被删除）时不挂载，面板自然消失。
 */
@Composable
internal fun WidgetSheetHost(
    sheet: WidgetSheet?,
    caps: Capabilities,
    customHotkeys: List<CustomHotkey>,
    sound: SoundPort,
    icon: IconPort,
    vibe: VibePort,
    /** PC 共享文件夹快照（0.36.0 文件夹属性面板绑定选择）。 */
    folderRoots: List<FolderRoot> = emptyList(),
    /** PC 磁贴板摘要（0.42.0 磁贴板属性面板绑定选择）。 */
    tileBoards: List<TileBoardSummary> = emptyList(),
    /** PC 指定默认板 id（0.47：属性面板默认徽标）。 */
    tileDefaultBoardId: String? = null,
    scheme: LayoutScheme,
    /** 被编辑组件所在页下标（0.27.0 多页：属性面板回写恒作用该页）。 */
    pageIndex: Int,
    onDraftChange: (LayoutScheme) -> Unit,
    onDismiss: () -> Unit,
) {
    when (sheet) {
        is WidgetSheet.Property -> {
            val widget = scheme.findWidget(sheet.widgetId) ?: return
            WidgetPropertySheet(
                widget = widget,
                scheme = scheme,
                pageIndex = pageIndex,
                caps = caps,
                customHotkeys = customHotkeys,
                sound = sound,
                icon = icon,
                vibe = vibe,
                folderRoots = folderRoots,
                tileBoards = tileBoards,
                tileDefaultBoardId = tileDefaultBoardId,
                onDraftChange = onDraftChange,
                onDismiss = onDismiss,
            )
        }
        null -> Unit
    }
}
