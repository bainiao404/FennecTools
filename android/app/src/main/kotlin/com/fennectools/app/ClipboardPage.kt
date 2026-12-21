package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import androidx.compose.runtime.Composable
import com.fennectools.core.clipboard.ClipboardController
import com.fennectools.core.clipboard.ClipboardItem
import com.fennectools.feature.clipboard.ClipboardScreen
import com.fennectools.core.protocol.Capabilities

/**
 * S4：剪贴板页装配（0.30.0：本地历史不要求连接；0.31.0 点按=快捷粘贴到 PC）。
 */
@Composable
fun ClipboardPage(
    controller: ClipboardController,
    caps: Capabilities,
    connected: Boolean,
    onSaveImage: (ClipboardController, ClipboardItem) -> Unit,
) {
    ClipboardScreen(
        ui = controller.uiState().copy(
            peerTextSupported = caps.clipboardTables,
            peerImageSupported = caps.clipboardTables,
            connected = connected,
            peerPasteSupported = caps.clipboardTables,
        ),
        onCopyText = { controller.copyTextToClipboard(it) },
        onSaveImage = { item -> onSaveImage(controller, item) },
        onDelete = { controller.delete(it.id) },
        onClearAll = { controller.clearAll() },
        onPasteToPc = { controller.pasteToPc(it) },
        onCancelPaste = { controller.cancelPaste() },
        onSelectTable = { controller.selectTable(it) },
        onPin = { controller.pin(it) },
        onResync = { controller.requestSync() },
    )
}