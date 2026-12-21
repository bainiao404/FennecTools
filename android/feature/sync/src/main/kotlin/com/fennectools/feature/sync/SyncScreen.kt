package com.fennectools.feature.sync

import com.fennectools.core.sync.*

import android.net.Uri
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.fennectools.core.designsystem.MiDimens
import com.fennectools.core.designsystem.MiExt
import com.fennectools.core.designsystem.MiIcon
import com.fennectools.core.designsystem.MiIcons
import com.fennectools.core.designsystem.MiTokens
import com.fennectools.core.designsystem.components.MiButton
import com.fennectools.core.designsystem.components.MiChip
import com.fennectools.core.designsystem.components.MiCard
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/** PC 共享根候选（仅 PC 已开放写入 + 同步就绪的根）。 */
data class SyncRootOption(
    val id: String,
    val name: String,
    val path: String,
    val itemCount: Int,
)

data class SyncProfileItem(
    val id: String,
    val rootId: String,
    val rootName: String,
    val treeUri: String,
    val lanAuto: Boolean,
    val btSync: Boolean,
    val deleteGuard: Boolean,
    val deleteThreshold: Int,
    val keepConflictCopy: Boolean,
    val lastSyncAt: Long,
    val lastResult: Int,
    val lastError: String,
)

data class SyncStatusItem(
    val profileId: String,
    val phase: String,
    val message: String,
    val done: Int,
    val total: Int,
    val deleteCount: Int,
    val waitingConfirm: Boolean,
)

data class SyncConflictItem(
    val id: Long,
    val profileId: String,
    val path: String,
    val kind: Int,
    val winner: Int,
    val detail: String,
    val copyPath: String,
    val at: Long,
)

data class SyncUiState(
    val profiles: List<SyncProfileItem> = emptyList(),
    val status: SyncStatusItem? = null,
    val conflicts: List<SyncConflictItem> = emptyList(),
    val rootOptions: List<SyncRootOption> = emptyList(),
    val connected: Boolean = false,
    val linkKind: String? = null,
    val peerSupportsSync: Boolean = false,
)

/**
 * 同步页（0.41.0）：LAN 自动默认开、蓝牙默认关；批量删除保护/冲突副本可配置。
 * 无状态组合：数据由 :app SyncController/Room 提供，SAF 选目录在本页发起。
 */
@Composable
fun SyncScreen(
    state: SyncUiState,
    onSyncNow: (String) -> Unit,
    onCancel: () -> Unit,
    onUpdateProfile: (SyncProfileItem) -> Unit,
    onRemoveProfile: (String) -> Unit,
    onAddProfile: (rootId: String, rootName: String, treeUri: Uri, lanAuto: Boolean, btSync: Boolean, deleteGuard: Boolean, deleteThreshold: Int, keepConflictCopy: Boolean) -> Unit,
    onConfirmDeletes: () -> Unit,
    onSkipDeletes: () -> Unit,
    onShowConflicts: (String) -> Unit,
) {
    var pendingRoot by remember { mutableStateOf<SyncRootOption?>(null) }
    var pickedTreeUri by remember { mutableStateOf<Uri?>(null) }
    var showConflictFor by remember { mutableStateOf<String?>(null) }

    val treePicker = rememberLauncherForActivityResult(
        ActivityResultContracts.OpenDocumentTree(),
    ) { uri: Uri? ->
        if (uri != null) {
            pickedTreeUri = uri
        }
    }

    Column(
        modifier = Modifier
            .fillMaxSize()
            .padding(
                start = MiDimens.PageHorizontal,
                end = MiDimens.PageHorizontal,
                top = MiDimens.PageTop,
                bottom = MiDimens.PageBottom,
            ),
        verticalArrangement = Arrangement.spacedBy(MiDimens.CardGap),
    ) {
        StatusCard(state, onCancel, onConfirmDeletes, onSkipDeletes)

        LazyColumn(verticalArrangement = Arrangement.spacedBy(10.dp)) {
            items(state.profiles, key = { it.id }) { profile ->
                ProfileCard(
                    profile = profile,
                    active = state.status?.profileId == profile.id,
                    onSyncNow = { onSyncNow(profile.id) },
                    onUpdate = { onUpdateProfile(it) },
                    onRemove = { onRemoveProfile(profile.id) },
                    onShowConflicts = {
                        showConflictFor = profile.id
                        onShowConflicts(profile.id)
                    },
                )
            }
            item {
                AddCard(
                    state = state,
                    pendingRoot = pendingRoot,
                    treeUri = pickedTreeUri,
                    onSelectRoot = { pendingRoot = it },
                    onPickTree = { treePicker.launch(null) },
                    onAdd = { options ->
                        val root = pendingRoot
                        val uri = pickedTreeUri
                        if (root != null && uri != null) {
                            onAddProfile(
                                root.id,
                                root.name,
                                uri,
                                options.first,
                                options.second,
                                options.third,
                                options.fourth,
                                options.fifth,
                            )
                            pendingRoot = null
                            pickedTreeUri = null
                        }
                    },
                    onCancel = {
                        pendingRoot = null
                        pickedTreeUri = null
                    },
                )
            }
        }
    }

    if (showConflictFor != null) {
        AlertDialog(
            onDismissRequest = { showConflictFor = null },
            title = { Text("最近冲突") },
            text = {
                val items = state.conflicts.filter { it.profileId == showConflictFor }
                if (items.isEmpty()) {
                    Text("暂无冲突记录")
                } else {
                    LazyColumn {
                        items(items, key = { it.id }) { conflict ->
                            Column(Modifier.padding(vertical = 6.dp)) {
                                Text(conflict.path, fontWeight = FontWeight.SemiBold)
                                Text(
                                    "${formatTime(conflict.at)} · ${if (conflict.winner == 0) "PC 胜出" else "手机胜出"}",
                                    style = MaterialTheme.typography.bodySmall,
                                    color = MiExt.textTertiary,
                                )
                                if (conflict.detail.isNotBlank()) {
                                    Text(
                                        conflict.detail,
                                        style = MaterialTheme.typography.bodySmall,
                                        color = MiExt.textTertiary,
                                    )
                                }
                            }
                        }
                    }
                }
            },
            confirmButton = {
                TextButton(onClick = { showConflictFor = null }) { Text("关闭") }
            },
        )
    }
}

@Composable
private fun StatusCard(
    state: SyncUiState,
    onCancel: () -> Unit,
    onConfirmDeletes: () -> Unit,
    onSkipDeletes: () -> Unit,
) {
    val status = state.status
    MiCard(Modifier.fillMaxWidth()) {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Box(
                    Modifier
                        .size(38.dp)
                        .clip(CircleShape)
                        .background(MiTokens.AccentTint),
                    contentAlignment = Alignment.Center,
                ) {
                    MiIcon(
                        MiIcons.Rotate,
                        contentDescription = null,
                        tint = MiTokens.Accent,
                        modifier = Modifier.size(20.dp),
                    )
                }
                Spacer(Modifier.width(12.dp))
                Column(Modifier.weight(1f)) {
                    Text(
                        when {
                            status == null -> if (state.connected) "空闲" else "未连接"
                            status.waitingConfirm -> "等待删除确认"
                            else -> status.phase
                        },
                        style = MaterialTheme.typography.titleSmall,
                        fontWeight = FontWeight.SemiBold,
                    )
                    Text(
                        when {
                            !state.peerSupportsSync -> "PC 需升级到 0.41.0 才支持双向同步"
                            !state.connected -> "连接 PC 后自动同步（LAN 默认开）"
                            state.linkKind == "BLUETOOTH" && state.profiles.none { it.btSync } ->
                                "蓝牙同步默认关闭；可在此开启"
                            else -> "PC ↔ 手机双向镜像 · 最新修改优先 · 全量校验"
                        },
                        style = MaterialTheme.typography.bodySmall,
                        color = MiExt.textTertiary,
                    )
                }
                if (status != null) {
                    TextButton(onClick = onCancel) { Text("取消") }
                }
            }
            if (status != null && status.message.isNotBlank()) {
                Text(status.message, style = MaterialTheme.typography.bodySmall, color = MiExt.textTertiary)
            }
            if (status?.waitingConfirm == true) {
                Text(
                    "本次将删除 ${status.deleteCount} 项；确认后按严格镜像执行。",
                    style = MaterialTheme.typography.bodySmall,
                    color = MiTokens.Danger,
                )
            }
        }
    }
    // 删除确认改为模态对话框：行内并排/堆叠按钮在真机上会互相串（点"确认"落到"跳过"），
    // 且破坏性操作用模态确认更合适（0.41.0 真机 E2E 修复）。
    if (status?.waitingConfirm == true) {
        AlertDialog(
            // 点外部/返回不自动"跳过"：必须显式选择，避免误触把用户决策当作跳过
            onDismissRequest = {},
            title = { Text("确认批量删除") },
            text = {
                Text(
                    "本次将删除 ${status.deleteCount} 项（PC 已删除，按严格镜像同步到手机）。" +
                        "确认后立即执行，跳过则保留文件。",
                )
            },
            confirmButton = {
                TextButton(onClick = onConfirmDeletes) { Text("确认本次删除") }
            },
            dismissButton = {
                TextButton(onClick = onSkipDeletes) { Text("跳过删除") }
            },
        )
    }
}

@Composable
private fun ProfileCard(
    profile: SyncProfileItem,
    active: Boolean,
    onSyncNow: () -> Unit,
    onUpdate: (SyncProfileItem) -> Unit,
    onRemove: () -> Unit,
    onShowConflicts: () -> Unit,
) {
    MiCard(Modifier.fillMaxWidth()) {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(2.dp)) {
                    Text(profile.rootName, style = MaterialTheme.typography.titleSmall, fontWeight = FontWeight.SemiBold)
                    Text(
                        "上次同步 ${if (profile.lastSyncAt > 0) formatTime(profile.lastSyncAt) else "未同步"}" +
                            if (profile.lastError.isNotBlank()) " · ${profile.lastError}" else "",
                        style = MaterialTheme.typography.bodySmall,
                        color = MiExt.textTertiary,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                    )
                }
                if (active) {
                    Text("同步中", color = MiTokens.Accent, fontSize = 12.sp)
                }
            }

            ToggleRow("LAN 自动同步", profile.lanAuto) {
                onUpdate(profile.copy(lanAuto = it))
            }
            ToggleRow("蓝牙同步（低速）", profile.btSync) {
                onUpdate(profile.copy(btSync = it))
            }
            ToggleRow("批量删除保护", profile.deleteGuard) {
                onUpdate(profile.copy(deleteGuard = it))
            }
            if (profile.deleteGuard) {
                ThresholdChips(profile.deleteThreshold) {
                    onUpdate(profile.copy(deleteThreshold = it))
                }
            }
            ToggleRow("保留冲突副本", profile.keepConflictCopy) {
                onUpdate(profile.copy(keepConflictCopy = it))
            }

            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                MiButton(text = "立即同步", onClick = onSyncNow)
                MiButton(text = "冲突记录", onClick = onShowConflicts)
                MiButton(text = "移除", onClick = onRemove)
            }
        }
    }
}

/** 批量删除阈值（方案 D15：100/500/1000 可选，默认 1000）。 */
@Composable
private fun ThresholdChips(threshold: Int, onSelect: (Int) -> Unit) {
    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
        listOf(100, 500, 1000).forEach { value ->
            MiChip(
                text = "$value 项",
                selected = threshold == value,
                onClick = { onSelect(value) },
            )
        }
    }
}

@Composable
private fun ToggleRow(title: String, checked: Boolean, onToggle: (Boolean) -> Unit) {
    Row(
        Modifier.fillMaxWidth(),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text(title, style = MaterialTheme.typography.bodyMedium, modifier = Modifier.weight(1f))
        Switch(checked = checked, onCheckedChange = onToggle)
    }
}

@Composable
private fun AddCard(
    state: SyncUiState,
    pendingRoot: SyncRootOption?,
    treeUri: Uri?,
    onSelectRoot: (SyncRootOption) -> Unit,
    onPickTree: () -> Unit,
    onAdd: (Quintuple<Boolean, Boolean, Boolean, Int, Boolean>) -> Unit,
    onCancel: () -> Unit,
) {
    var lanAuto by remember(pendingRoot?.id) { mutableStateOf(true) }
    var btSync by remember(pendingRoot?.id) { mutableStateOf(false) }
    var deleteGuard by remember(pendingRoot?.id) { mutableStateOf(false) }
    var deleteThreshold by remember(pendingRoot?.id) { mutableIntStateOf(1000) }
    var conflictCopy by remember(pendingRoot?.id) { mutableStateOf(false) }

    MiCard(Modifier.fillMaxWidth()) {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
            Text("添加同步目录", style = MaterialTheme.typography.titleSmall, fontWeight = FontWeight.SemiBold)
            if (!state.peerSupportsSync) {
                Text(
                    "PC 未声明双向同步能力；升级 PC 端后这里会出现可同步的共享目录。",
                    style = MaterialTheme.typography.bodySmall,
                    color = MiExt.textTertiary,
                )
            } else if (state.rootOptions.isEmpty()) {
                Text(
                    "PC 还没有开放写入的共享目录；先在 PC 共享页打开「允许手机写入」。",
                    style = MaterialTheme.typography.bodySmall,
                    color = MiExt.textTertiary,
                )
            } else {
                Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
                    state.rootOptions.forEach { root ->
                        Row(
                            Modifier
                                .fillMaxWidth()
                                .clip(RoundedCornerShape(12.dp))
                                .clickable { onSelectRoot(root) }
                                .padding(8.dp),
                            verticalAlignment = Alignment.CenterVertically,
                        ) {
                            MiIcon(MiIcons.Folder, contentDescription = null, tint = MiTokens.Danger)
                            Spacer(Modifier.width(8.dp))
                            Column {
                                Text(root.name, style = MaterialTheme.typography.bodyMedium)
                                Text(
                                    root.path,
                                    style = MaterialTheme.typography.bodySmall,
                                    color = MiExt.textTertiary,
                                    maxLines = 1,
                                    overflow = TextOverflow.Ellipsis,
                                )
                            }
                        }
                    }
                }
            }

            if (pendingRoot != null) {
                val pickedName = treeUri
                    ?.lastPathSegment
                    ?.substringAfterLast(':')
                    ?.substringAfterLast('/')
                    ?.takeIf { it.isNotEmpty() }
                Text(
                    if (pickedName == null) {
                        "已选择 PC：${pendingRoot.name}（手机目录未选择）"
                    } else {
                        "已选择 PC：${pendingRoot.name} · 手机目录：$pickedName"
                    },
                    style = MaterialTheme.typography.bodySmall,
                    color = MiTokens.Accent,
                )
                MiButton(text = if (pickedName == null) "选择手机目录" else "更换手机目录", onClick = onPickTree)
                ToggleRow("LAN 自动同步", lanAuto) { lanAuto = it }
                ToggleRow("蓝牙同步（低速）", btSync) { btSync = it }
                ToggleRow("批量删除保护", deleteGuard) { deleteGuard = it }
                if (deleteGuard) {
                    ThresholdChips(deleteThreshold) { deleteThreshold = it }
                }
                ToggleRow("保留冲突副本", conflictCopy) { conflictCopy = it }
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    MiButton(
                        text = "创建同步",
                        enabled = treeUri != null,
                        onClick = {
                            onAdd(Quintuple(lanAuto, btSync, deleteGuard, deleteThreshold, conflictCopy))
                        },
                    )
                    MiButton(text = "取消", onClick = onCancel)
                }
            } else if (treeUri != null) {
                Text(
                    "已选择手机目录，请先选择 PC 共享目录。",
                    style = MaterialTheme.typography.bodySmall,
                    color = MiTokens.Danger,
                )
            }
        }
    }
}

private fun formatTime(at: Long): String =
    SimpleDateFormat("MM-dd HH:mm", Locale.US).format(Date(at))

private data class Quintuple<A, B, C, D, E>(
    val first: A,
    val second: B,
    val third: C,
    val fourth: D,
    val fifth: E,
)
