package com.simpletouch.app

import androidx.compose.runtime.Composable
import com.simpletouch.feature.clipboard.ClipboardController
import com.simpletouch.feature.clipboard.ClipboardItem
import com.simpletouch.feature.clipboard.ClipboardScreen
import com.simpletouch.protocol.Capabilities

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