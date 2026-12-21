package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import android.net.Uri
import androidx.compose.runtime.Composable
import com.fennectools.feature.sync.SyncProfileItem
import com.fennectools.feature.sync.SyncRootOption
import com.fennectools.feature.sync.SyncScreen
import com.fennectools.feature.sync.SyncUiState
import com.fennectools.core.workspace.FolderController
import com.fennectools.core.protocol.Capabilities

/**
 * S4：文件夹同步页装配（方案列表/进度/删除保护/冲突入口）。
 *
 * SAF 持久化授权属 Activity 能力，经 [onTakePersistablePermission] 回调。
 */
@Composable
fun SyncPage(
    sync: SyncController,
    folder: FolderController,
    connected: Boolean,
    linkKind: String?,
    caps: Capabilities,
    onTakePersistablePermission: (Uri) -> Unit,
) {
    val profileUiList = sync.profiles.value.map { profile ->
        SyncProfileItem(
            id = profile.id,
            rootId = profile.rootId,
            rootName = profile.rootName,
            treeUri = profile.treeUri,
            lanAuto = profile.lanAuto,
            btSync = profile.btSync,
            deleteGuard = profile.deleteGuard,
            deleteThreshold = profile.deleteThreshold,
            keepConflictCopy = profile.keepConflictCopy,
            lastSyncAt = profile.lastSyncAt,
            lastResult = profile.lastResult,
            lastError = profile.lastError,
        )
    }
    val statusUi = sync.status.value?.let {
        com.fennectools.feature.sync.SyncStatusItem(
            profileId = it.profileId,
            phase = it.phase,
            message = it.message,
            done = it.done,
            total = it.total,
            deleteCount = it.deleteCount,
            waitingConfirm = it.waitingConfirm,
        )
    }
    val rootOptions = folder.roots.value
        .filter { it.writable && it.syncReady }
        .map { SyncRootOption(it.id, it.name, it.path, it.itemCount) }
    SyncScreen(
        state = SyncUiState(
            profiles = profileUiList,
            status = statusUi,
            rootOptions = rootOptions,
            connected = connected,
            linkKind = linkKind,
            peerSupportsSync = caps.folderSync,
        ),
        onSyncNow = { sync.syncNow(it) },
        onCancel = { sync.cancel() },
        onUpdateProfile = { sync.updateProfile(it.toController()) },
        onRemoveProfile = { sync.removeProfile(it) },
        onAddProfile = { rootId, rootName, uri, lanAuto, btSync, deleteGuard, threshold, copy ->
            onTakePersistablePermission(uri)
            sync.addProfile(
                rootId, rootName, uri, lanAuto, btSync, deleteGuard, threshold, copy,
            )
        },
        onConfirmDeletes = { sync.confirmDeletes() },
        onSkipDeletes = { sync.skipDeletes() },
        onShowConflicts = { sync.refreshConflicts(it) },
    )
}

private fun SyncProfileItem.toController(): SyncController.SyncProfileUi =
    SyncController.SyncProfileUi(
        id = id,
        rootId = rootId,
        rootName = rootName,
        treeUri = treeUri,
        lanAuto = lanAuto,
        btSync = btSync,
        deleteGuard = deleteGuard,
        deleteThreshold = deleteThreshold,
        keepConflictCopy = keepConflictCopy,
        lastSyncAt = lastSyncAt,
        lastResult = lastResult,
        lastError = lastError,
    )