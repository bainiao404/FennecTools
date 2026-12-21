package com.fennectools.feature.workspace

import com.fennectools.core.workspace.*

import android.net.Uri
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Dialog
import com.fennectools.core.designsystem.MiIcon
import com.fennectools.core.designsystem.MiTokens
import com.fennectools.core.designsystem.components.MiRadioDot
import com.fennectools.core.designsystem.components.MiSlider
import com.fennectools.core.protocol.Capabilities
import com.fennectools.core.protocol.CustomHotkey
import kotlin.math.roundToInt
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

/**
 * 弹层共用件（0.18.0）：居中弹层骨架/量化滑杆/「无」清除行/SAF 导入/资源选项行——
 * 收敛六个弹层逐字复制的模板代码（Dialog 骨架×6、滑杆量化四件套×6、「无」行×3、
 * 导入 launcher×2、选项行×2）。
 */

/** 居中弹层容器（配置/选择弹层统一骨架）：Surface(22dp MIUI 卡片圆角) + 限高内部滚动列（弹层恒不出屏）。 */
@Composable
internal fun SheetDialog(
    onDismiss: () -> Unit,
    tag: String? = null,
    content: @Composable ColumnScope.() -> Unit,
) {
    Dialog(onDismissRequest = onDismiss) {
        Surface(
            shape = MaterialTheme.shapes.large,
            color = MaterialTheme.colorScheme.surface,
            modifier = if (tag != null) Modifier.testTag(tag) else Modifier,
        ) {
            Column(
                modifier = Modifier.fillMaxWidth()
                    .heightIn(max = CONFIG_DIALOG_MAX_HEIGHT)
                    .verticalScroll(rememberScrollState())
                    .padding(16.dp),
                verticalArrangement = Arrangement.spacedBy(8.dp),
                content = content,
            )
        }
    }
}

/**
 * 量化滑杆（滑杆四件套收敛）：[step] 步进 + 范围钳制 + 圆整——旋钮 5°/滚轮 8dp/
 * 摇杆 5%/音量与强度 5%/段时长 10ms 六处共用。Material3 1.3 Slider 对测试注入的
 * drag/tap 不响应（经验 #38），androidTest 一律走 a11y SetProgress。
 */
@Composable
internal fun QuantizedSlider(
    value: Float,
    onValueChange: (Float) -> Unit,
    range: ClosedFloatingPointRange<Float>,
    step: Float,
    modifier: Modifier = Modifier,
) {
    MiSlider(
        value = value.coerceIn(range.start, range.endInclusive),
        onValueChange = { raw ->
            onValueChange(((raw / step).roundToInt() * step).coerceIn(range.start, range.endInclusive))
        },
        valueRange = range,
        steps = ((range.endInclusive - range.start) / step).toInt() - 1,
        modifier = modifier,
    )
}

/** 「无（…）」清除行（三弹层共用）：MIUI 单选圆点 + 行标签；点击回调清除（不触发其余行）。 */
@Composable
internal fun ClearOptionRow(
    label: String,
    selected: Boolean,
    tag: String,
    onClear: () -> Unit,
) {
    Row(
        modifier = Modifier.fillMaxWidth()
            .heightIn(min = 48.dp)
            .clip(MaterialTheme.shapes.medium)
            .clickable(onClick = onClear)
            .testTag(tag)
            .padding(horizontal = 10.dp, vertical = 8.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        MiRadioDot(selected = selected)
        Text(
            label,
            style = MaterialTheme.typography.bodyMedium,
            modifier = Modifier
                .padding(start = 12.dp)
                .weight(1f, fill = true),
        )
    }
}

/** 资源选项行（音效/震动弹层共用；图标弹层为网格布局不走本行）：单选圆点+可选彩色图标+名称+试听/试震+可选编辑/删除。 */
@Composable
internal fun ResourceOptionRow(
    tag: String,
    label: String,
    selected: Boolean,
    previewLabel: String,
    onPick: () -> Unit,
    onPreview: () -> Unit,
    onEdit: (() -> Unit)? = null,
    onEditTag: String? = null,
    onDelete: (() -> Unit)? = null,
    leadingIcon: Int? = null,
    leadingTint: Color = MiTokens.IconNeutral,
) {
    Row(
        modifier = Modifier.fillMaxWidth()
            .heightIn(min = 48.dp)
            .clip(MaterialTheme.shapes.medium)
            .clickable(onClick = onPick)
            .testTag(tag)
            .padding(horizontal = 10.dp, vertical = 2.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        MiRadioDot(selected = selected)
        if (leadingIcon != null) {
            Spacer(modifier = Modifier.width(8.dp))
            MiIcon(
                icon = leadingIcon,
                contentDescription = null,
                modifier = Modifier.size(20.dp),
                tint = leadingTint,
            )
        }
        Text(
            label,
            style = MaterialTheme.typography.bodyMedium,
            modifier = Modifier
                .padding(start = 10.dp)
                .weight(1f, fill = true),
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
        )
        TextButton(onClick = onPreview) { Text(previewLabel) }
        if (onEdit != null && onEditTag != null) {
            TextButton(onClick = onEdit, modifier = Modifier.testTag(onEditTag)) { Text("编辑") }
        }
        onDelete?.let { del -> TextButton(onClick = del) { Text("删除") } }
    }
}

/**
 * SAF 导入动作（两弹层共用）：OpenDocument launcher + IO 线程导入 + 主线程结果回填
 * （成功 [onSuccess]/失败 [onError]，调用方持各自 selected/error 状态）。[onImport]
 * 为 null 时返回空动作（弹层隐藏导入入口的装配语义）。
 */
@Composable
internal fun rememberImportAction(
    mimeTypes: Array<String>,
    onImport: ((Uri) -> String?)?,
    onSuccess: (String) -> Unit,
    onError: () -> Unit,
): () -> Unit {
    val scope = rememberCoroutineScope()
    val launcher = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri == null || onImport == null) return@rememberLauncherForActivityResult
        scope.launch(Dispatchers.IO) {
            val newId = onImport(uri)
            withContext(Dispatchers.Main) {
                if (newId != null) onSuccess(newId) else onError()
            }
        }
    }
    return if (onImport == null) {
        {}
    } else {
        { launcher.launch(mimeTypes) }
    }
}

/**
 * 同弹层选键面板（统一属性面板共用，0.18.0 收敛两处相同回写结构；0.19.0 挂入属性面板）：
 * 滚动容器 + [KeyPickList] + 返回按钮。二级面板在同一弹层内按状态切换内容
 * （不叠二级弹窗，0.12.0 经验 #36）。[placedKeys] 已放置去重（手势组件方向绑定传空集）。
 */
@Composable
internal fun KeyPickPane(
    caps: Capabilities,
    customHotkeys: List<CustomHotkey>,
    onPick: (HotkeyBinding) -> Unit,
    onBack: () -> Unit,
    placedKeys: Set<Any> = emptySet(),
) {
    Column(
        modifier = Modifier.fillMaxWidth()
            .heightIn(max = CONFIG_DIALOG_MAX_HEIGHT)
            .verticalScroll(rememberScrollState())
            .padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(4.dp),
    ) {
        Text("选择按键", style = MaterialTheme.typography.titleMedium)
        KeyPickList(caps = caps, customHotkeys = customHotkeys, onPick = onPick, placedKeys = placedKeys)
        TextButton(onClick = onBack, modifier = Modifier.align(Alignment.End)) { Text("返回") }
    }
}
