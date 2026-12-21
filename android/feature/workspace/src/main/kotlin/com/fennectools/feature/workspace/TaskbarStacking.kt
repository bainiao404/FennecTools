package com.fennectools.feature.workspace

import com.fennectools.core.protocol.ProtocolConsts

/**
 * 任务栏堆叠分组（0.25.0）：按 iconId 把同应用多窗口合并为一组（纯函数，JVM 可测）。
 *
 * - iconId = MD5(窗口 identity=exe 路径/AUMID)：同应用多窗口恒同值，**协议 v1.6 与 PC 端
 *   零改动**——PC 快照已按 z 序给出条目（固定项槽位匹配合并后的窗口在最前），组员保持
 *   快照原序=PC z 序（最上层窗口在首）
 * - 分组位置=该 iconId 首个成员在快照中的位置（固定项槽位语义保留），组间顺序同样按
 *   首现位置排布
 * - [stackEnabled]=false（属性面板开关关闭）时每条目独立一组=0.24.0 平铺行为
 * - 单成员组渲染与 0.24.0 条目完全一致（无角标、点按=ACTIVATE/LAUNCH、长按=关闭确认）
 */
data class TaskbarGroup(
    val iconId: String,
    val members: List<TaskbarItem>,
) {
    /** 组是否堆叠显示（仅多成员组有计数角标与窗口列表弹层）。 */
    val stacked: Boolean get() = members.size > 1

    /** 组内是否含运行窗口成员（纯固定项组无指示条，渲染语义与 0.24.0 单条目一致）。 */
    val hasWindow: Boolean
        get() = members.any { it.state != ProtocolConsts.Taskbar.ItemState.PINNED_NOT_RUNNING }

    /** 组聚合状态（指示条用）：任一前台→前台样式；全最小化→最小化样式；否则后台样式。 */
    val aggregateState: Int
        get() = when {
            members.any { it.state == ProtocolConsts.Taskbar.ItemState.FOREGROUND } ->
                ProtocolConsts.Taskbar.ItemState.FOREGROUND
            members.all { it.state == ProtocolConsts.Taskbar.ItemState.MINIMIZED } ->
                ProtocolConsts.Taskbar.ItemState.MINIMIZED
            else -> ProtocolConsts.Taskbar.ItemState.NORMAL
        }
}

/**
 * 分组入口：保持快照条目顺序按 iconId 归并（LinkedHashMap 保首现位置）；窗口列表弹层、
 * 计数角标的展示数据源。注意 iconId 由 PC 端 MD5 生成恒为 32 位 hex，此处不处理空值。
 */
fun groupTaskbarItems(items: List<TaskbarItem>, stackEnabled: Boolean): List<TaskbarGroup> {
    if (!stackEnabled) return items.map { TaskbarGroup(it.iconId, listOf(it)) }
    val byKey = LinkedHashMap<String, MutableList<TaskbarItem>>()
    items.forEach { item -> byKey.getOrPut(item.iconId) { mutableListOf() }.add(item) }
    return byKey.map { (key, members) -> TaskbarGroup(key, members) }
}
