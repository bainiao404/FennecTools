package com.fennectools.feature.workspace

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Card
import androidx.compose.material3.FilterChip
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties
import com.fennectools.core.protocol.CustomHotkey
import com.fennectools.core.protocol.MAX_HOTKEY_STEPS
import com.fennectools.core.protocol.HotkeyStep
import com.fennectools.core.protocol.ProtocolConsts

/**
 * 自定义键编辑器 testTag（androidTest 定位）：名称输入/保存按钮/各步骤「选择键位」按钮。
 */
const val CUSTOM_KEY_NAME_TAG = "custom_key_name"
const val CUSTOM_KEY_SAVE_TAG = "custom_key_save"
const val CUSTOM_KEY_PICK_BTN_PREFIX = "custom_key_pick_btn_"

/** 键位 chip testTag 前缀（完整 tag=前缀 + VK；androidTest 精确点选，避开分组标题模糊匹配）。 */
const val CUSTOM_KEY_VK_CHIP_PREFIX = "custom_key_vk_"

/**
 * 自定义快捷键编辑弹窗（0.7.0；0.18.0 自 feature/hotkeys 迁入 workspace——画布「新建/
 * 编辑自定义按键」与其唯一消费方同模块，feature/hotkeys 随之退役）：
 * 标签 + 多步键序（每步=修饰键 FilterChip + 分组键位选择）。
 * 0.45.0：键位目录追加「鼠标按键 / 滚轮」两组（[CustomMouseKeys]）——鼠标步骤使用
 * 本地保留 VK，触发时转换为 MOUSE_BUTTON/MOUSE_SCROLL，不使用修饰键（选中即清除并隐藏）。
 * [initial]=null 为新建；[onDelete] 仅编辑态提供。保存回调交上层持久化（SettingsStore.upsert）。
 */
@OptIn(ExperimentalLayoutApi::class)
@Composable
fun HotkeyEditorDialog(
    initial: CustomHotkey?,
    onDismiss: () -> Unit,
    onSave: (label: String, steps: List<HotkeyStep>) -> Unit,
    onDelete: (() -> Unit)? = null,
) {
    var label by remember { mutableStateOf(initial?.label ?: "") }
    var steps by remember {
        mutableStateOf(
            initial?.steps?.map { StepDraft(it.mods, it.vk) } ?: listOf(StepDraft())
        )
    }
    // 键位选择器展开的步骤下标（-1=全部收起），避免多步同时展开把弹窗撑爆
    var expandedStep by remember { mutableStateOf(-1) }

    val complete = label.isNotBlank() && steps.isNotEmpty() && steps.all { it.vk != null }
    val previewSteps = steps.mapNotNull { it.vk?.let { vk -> HotkeyStep(it.mods, vk) } }

    Dialog(
        onDismissRequest = onDismiss,
        properties = DialogProperties(usePlatformDefaultWidth = false),
    ) {
        Surface(
            modifier = Modifier
                .fillMaxWidth()
                .padding(16.dp),
            shape = MaterialTheme.shapes.large,
            color = MaterialTheme.colorScheme.surface,
            tonalElevation = 6.dp,
        ) {
            Column(
                modifier = Modifier
                    .padding(16.dp)
                    .verticalScroll(rememberScrollState()),
                verticalArrangement = Arrangement.spacedBy(10.dp),
            ) {
                Text(
                    if (initial == null) "新建自定义快捷键" else "编辑自定义快捷键",
                    style = MaterialTheme.typography.titleMedium,
                )

                OutlinedTextField(
                    value = label,
                    onValueChange = { if (it.length <= 16) label = it },
                    label = { Text("按钮名称") },
                    placeholder = { Text("如：打开运行") },
                    singleLine = true,
                    modifier = Modifier.fillMaxWidth().testTag(CUSTOM_KEY_NAME_TAG),
                )

                if (previewSteps.isNotEmpty()) {
                    Text(
                        "预览：${HotkeyKeyCatalog.comboLabel(previewSteps)}",
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                }

                steps.forEachIndexed { index, draft ->
                    StepCard(
                        index = index,
                        draft = draft,
                        expanded = expandedStep == index,
                        total = steps.size,
                        onModsToggle = { bit ->
                            steps = steps.mapIndexed { i, s ->
                                if (i == index && !CustomMouseKeys.isMouseVk(s.vk ?: 0)) {
                                    s.copy(mods = s.mods xor bit)
                                } else {
                                    s
                                }
                            }
                        },
                        onVkSelect = { vk ->
                            steps = steps.mapIndexed { i, s ->
                                if (i == index) {
                                    // 鼠标动作不使用修饰键（0.45.0）：选中即清除
                                    s.copy(vk = vk, mods = if (CustomMouseKeys.isMouseVk(vk)) 0 else s.mods)
                                } else {
                                    s
                                }
                            }
                            expandedStep = -1
                        },
                        onToggleExpand = { expandedStep = if (expandedStep == index) -1 else index },
                        onRemove = {
                            steps = steps.filterIndexed { i, _ -> i != index }
                            if (expandedStep == index) expandedStep = -1
                        },
                        onMoveUp = {
                            steps = steps.toMutableList().apply {
                                val tmp = this[index - 1]
                                this[index - 1] = this[index]
                                this[index] = tmp
                            }
                        },
                        onMoveDown = {
                            steps = steps.toMutableList().apply {
                                val tmp = this[index + 1]
                                this[index + 1] = this[index]
                                this[index] = tmp
                            }
                        },
                    )
                }

                if (steps.size < MAX_HOTKEY_STEPS) {
                    OutlinedButton(
                        onClick = {
                            steps = steps + StepDraft()
                            expandedStep = steps.size - 1
                        },
                        modifier = Modifier.fillMaxWidth(),
                    ) {
                        Text("＋ 添加步骤（${steps.size}/$MAX_HOTKEY_STEPS）")
                    }
                }

                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    if (onDelete != null) {
                        Button(
                            onClick = onDelete,
                            colors = ButtonDefaults.buttonColors(
                                containerColor = MaterialTheme.colorScheme.error,
                                contentColor = MaterialTheme.colorScheme.onError,
                            ),
                        ) {
                            Text("删除")
                        }
                    }
                    Spacer(modifier = Modifier.weight(1f))
                    TextButton(onClick = onDismiss) { Text("取消") }
                    Button(
                        onClick = {
                            onSave(
                                label.trim(),
                                steps.map {
                                    val vk = it.vk!!
                                    // 兜底：鼠标步骤不落修饰键（0.45.0）
                                    HotkeyStep(
                                        if (CustomMouseKeys.isMouseVk(vk)) 0 else it.mods,
                                        vk,
                                    )
                                },
                            )
                        },
                        enabled = complete,
                        modifier = Modifier.testTag(CUSTOM_KEY_SAVE_TAG),
                    ) {
                        Text("保存")
                    }
                }
            }
        }
    }
}

/** 编辑器步骤草稿：vk=null 表示尚未选主键。 */
private data class StepDraft(val mods: Int = 0, val vk: Int? = null)

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun StepCard(
    index: Int,
    draft: StepDraft,
    expanded: Boolean,
    total: Int,
    onModsToggle: (Int) -> Unit,
    onVkSelect: (Int) -> Unit,
    onToggleExpand: () -> Unit,
    onRemove: () -> Unit,
    onMoveUp: () -> Unit,
    onMoveDown: () -> Unit,
) {
    Card(modifier = Modifier.fillMaxWidth()) {
        val mouseKey = draft.vk?.let(CustomMouseKeys::isMouseVk) == true
        Column(
            modifier = Modifier.padding(10.dp),
            verticalArrangement = Arrangement.spacedBy(8.dp),
        ) {
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(4.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text("步骤 ${index + 1}", style = MaterialTheme.typography.bodyMedium)
                Spacer(modifier = Modifier.weight(1f))
                TextButton(onClick = onMoveUp, enabled = index > 0) { Text("↑") }
                TextButton(onClick = onMoveDown, enabled = index < total - 1) { Text("↓") }
                TextButton(onClick = onRemove, enabled = total > 1) { Text("删除") }
            }

            if (mouseKey) {
                Text(
                    "鼠标动作：单击 / 一格滚动，不使用修饰键",
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
            } else {
                Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    listOf(
                        "Ctrl" to ProtocolConsts.KeyMods.CTRL,
                        "Shift" to ProtocolConsts.KeyMods.SHIFT,
                        "Alt" to ProtocolConsts.KeyMods.ALT,
                        "Win" to ProtocolConsts.KeyMods.META,
                    ).forEach { (name, bit) ->
                        FilterChip(
                            selected = draft.mods and bit != 0,
                            onClick = { onModsToggle(bit) },
                            label = { Text(name) },
                        )
                    }
                }
            }

            OutlinedButton(
                onClick = onToggleExpand,
                modifier = Modifier.fillMaxWidth().testTag(CUSTOM_KEY_PICK_BTN_PREFIX + index),
            ) {
                Text(draft.vk?.let { "主键：${HotkeyKeyCatalog.vkToLabel(it)}" } ?: "选择键位")
            }

            if (expanded) {
                HotkeyKeyCatalog.GROUPS.forEach { group ->
                    Text(
                        group.title,
                        style = MaterialTheme.typography.labelSmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                    FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                        group.keys.forEach { key ->
                            FilterChip(
                                selected = draft.vk == key.vk,
                                onClick = { onVkSelect(key.vk) },
                                label = { Text(key.label) },
                                modifier = Modifier.testTag(CUSTOM_KEY_VK_CHIP_PREFIX + key.vk),
                            )
                        }
                    }
                }
            }
        }
    }
}

/**
 * 键位词表（Windows VK 码，与 HOTKEY_KEYS 线上编码一致）：编辑器分组选择 + 组合键标签生成。
 * 媒体键直接用 VK_* 码（VK 与 hotkeys.json 同语义，PC 零转换注入）。
 * 0.45.0：末尾追加 [CustomMouseKeys] 的「鼠标按键 / 滚轮」组——这些保留 VK 只用于
 * 手机端自定义键数据，发送时转换为 MOUSE_* 事件，不会进入 HOTKEY_KEYS。
 */
object HotkeyKeyCatalog {

    data class KeyDef(val vk: Int, val label: String)
    data class Group(val title: String, val keys: List<KeyDef>)

    val GROUPS: List<Group> = listOf(
        Group("字母", ('A'..'Z').map { KeyDef(0x41 + (it - 'A'), it.toString()) }),
        Group("数字", ('0'..'9').map { KeyDef(0x30 + (it - '0'), it.toString()) }),
        Group("功能键", (1..12).map { KeyDef(0x70 + it - 1, "F$it") }),
        Group(
            "导航",
            listOf(
                KeyDef(0x0D, "Enter"), KeyDef(0x1B, "Esc"), KeyDef(0x09, "Tab"), KeyDef(0x20, "Space"),
                KeyDef(0x08, "Backspace"), KeyDef(0x2E, "Delete"), KeyDef(0x2D, "Insert"),
                KeyDef(0x24, "Home"), KeyDef(0x23, "End"), KeyDef(0x21, "PgUp"), KeyDef(0x22, "PgDn"),
                KeyDef(0x25, "←"), KeyDef(0x28, "↓"), KeyDef(0x26, "↑"), KeyDef(0x27, "→"),
                KeyDef(0x2C, "PrtSc"),
            ),
        ),
        Group(
            "媒体",
            listOf(
                KeyDef(0xAF, "音量+"), KeyDef(0xB0, "音量−"), KeyDef(0xAD, "静音"),
                KeyDef(0xB3, "播放/暂停"), KeyDef(0xB1, "上一曲"), KeyDef(0xB2, "下一曲"),
            ),
        ),
    ) + CustomMouseKeys.GROUPED.map { (title, defs) ->
        Group(title, defs.map { KeyDef(it.vk, it.label) })
    }

    private val VK_TO_LABEL: Map<Int, String> =
        GROUPS.flatMap { it.keys }.associate { it.vk to it.label }

    fun vkToLabel(vk: Int): String = VK_TO_LABEL[vk] ?: "VK 0x%02X".format(vk)

    /** 单步标签："Ctrl+Shift+S"；鼠标动作忽略修饰键直接显示「左键/滚轮上」（0.45.0）。 */
    fun stepLabel(step: HotkeyStep): String {
        CustomMouseKeys.label(step.vk)?.let { return it }
        return buildList {
            if (step.mods and ProtocolConsts.KeyMods.CTRL != 0) add("Ctrl")
            if (step.mods and ProtocolConsts.KeyMods.SHIFT != 0) add("Shift")
            if (step.mods and ProtocolConsts.KeyMods.ALT != 0) add("Alt")
            if (step.mods and ProtocolConsts.KeyMods.META != 0) add("Win")
            add(vkToLabel(step.vk))
        }.joinToString("+")
    }

    /** 键序标签："Ctrl+S → Ctrl+P"。 */
    fun comboLabel(steps: List<HotkeyStep>): String = steps.joinToString(" → ") { stepLabel(it) }
}
