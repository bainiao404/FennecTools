package com.fennectools.feature.messages

import android.net.Uri
import androidx.activity.compose.BackHandler
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.launch
import com.fennectools.core.chat.*
import com.fennectools.core.message.ChatMessage

/**
 * 消息页（0.46.0 改版）：会话列表 / 聊天时间线 / 文件 Tab / 附件面板 / 空态与离线态。
 *
 * 仍为纯无状态组合：数据由 :app MessagesPage（Room 快照）提供，回调交由 MainActivity 装配。
 * 顶栏在会话列表由 AppShell 全局 MiTopBar 承担；进入会话后 AppShell 隐藏全局顶栏，
 * 由本页自绘返回/身份/文件入口头部（对齐参考稿）。
 */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun MessagesScreen(
    state: MessagesUiState,
    onSelectPeer: (ConversationItem) -> Unit,
    onBack: () -> Unit,
    onSendText: (String) -> Unit,
    onSendAttachment: (Uri) -> Unit,
    onOpenAttachment: (String) -> Unit,
    onRetryMessage: (ChatMessage) -> Unit,
    onCancelTransfer: () -> Unit,
    onReconnect: () -> Unit,
) {
    BackHandler(enabled = state.selectedPeerKey != null, onBack = onBack)
    var sheetOpen by remember { mutableStateOf(false) }
    val picker = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri != null) onSendAttachment(uri)
    }

    if (state.selectedPeerKey == null) {
        ConversationList(
            state = state,
            onSelectPeer = onSelectPeer,
            onReconnect = onReconnect,
        )
    } else {
        ChatThread(
            state = state,
            onBack = onBack,
            onSendText = onSendText,
            onOpenAttachment = onOpenAttachment,
            onRetryMessage = onRetryMessage,
            onCancelTransfer = onCancelTransfer,
            onReconnect = onReconnect,
            onAddAttachment = { sheetOpen = true },
        )
    }

    if (sheetOpen) {
        ModalBottomSheet(
            onDismissRequest = { sheetOpen = false },
            containerColor = MaterialTheme.colorScheme.surface,
            shape = RoundedCornerShape(topStart = 26.dp, topEnd = 26.dp),
        ) {
            AttachmentSheet(
                onPick = { mime ->
                    sheetOpen = false
                    picker.launch(arrayOf(mime))
                },
                onDismiss = { sheetOpen = false },
            )
        }
    }
}
