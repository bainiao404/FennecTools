package com.fennectools.feature.messages

import com.fennectools.core.chat.*

import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.junit4.createComposeRule
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import com.fennectools.core.message.AttachmentMeta
import com.fennectools.core.message.ChatMessage
import com.fennectools.core.message.DeliveryState
import com.fennectools.core.message.MessageDirection
import com.fennectools.core.message.MessageKind
import com.fennectools.core.message.TransferState
import org.junit.Rule
import org.junit.Test

/** 0.46.0 消息页 Compose 回归：会话行 → 会话头/未读分隔/文件 Tab/空态。 */
class MessagesScreenTest {
    @get:Rule
    val composeRule = createComposeRule()

    private val peer = "lan:pc"
    private val now = System.currentTimeMillis()

    private fun incoming(id: Long, text: String, at: Long) = ChatMessage(
        id = id,
        peerKey = peer,
        direction = MessageDirection.IN,
        kind = MessageKind.TEXT,
        sentAtMs = at,
        text = text,
        delivery = DeliveryState.DELIVERED,
        seen = false,
    )

    private fun outgoing(id: Long, text: String, at: Long) = ChatMessage(
        id = id,
        peerKey = peer,
        direction = MessageDirection.OUT,
        kind = MessageKind.TEXT,
        sentAtMs = at,
        text = text,
        delivery = DeliveryState.DELIVERED,
        seen = true,
    )

    private fun fileMessage(id: Long, at: Long) = ChatMessage(
        id = id,
        peerKey = peer,
        direction = MessageDirection.IN,
        kind = MessageKind.FILE,
        sentAtMs = at,
        attachment = AttachmentMeta(
            name = "会议纪要_1124.md",
            size = 18_432,
            mime = "text/markdown",
            localPath = "",
        ),
        delivery = DeliveryState.DELIVERED,
        transfer = TransferState.COMPLETED,
        seen = false,
    )

    private fun baseState(selected: Boolean = false) = MessagesUiState(
        conversations = listOf(
            ConversationItem(
                peerKey = peer,
                peerName = "FennecTools.PC",
                preview = "收到！我看一下",
                lastMessageAtMs = now,
                unreadCount = 1,
                online = true,
                hasFiles = true,
            ),
        ),
        selectedPeerKey = if (selected) peer else null,
        selectedPeerName = if (selected) "FennecTools.PC" else "",
        messages = if (selected) {
            listOf(
                incoming(1, "会议纪要发你了", now - 120_000),
                fileMessage(2, now - 60_000),
                outgoing(3, "收到，我看一下", now - 30_000),
                incoming(4, "晚点把批注发你", now - 10_000),
            )
        } else {
            emptyList()
        },
        connected = true,
        canSend = selected,
        transportLabel = "局域网",
        unreadCountOnOpen = if (selected) 1 else 0,
    )

    private fun setScreen(initial: MessagesUiState) {
        var state by mutableStateOf(initial)
        composeRule.setContent {
            MessagesScreen(
                state = state,
                onSelectPeer = { item ->
                    state = baseState(selected = true).copy(
                        selectedPeerKey = item.peerKey,
                        selectedPeerName = item.peerName,
                        unreadCountOnOpen = item.unreadCount,
                    )
                },
                onBack = { state = baseState(selected = false) },
                onSendText = {},
                onSendAttachment = {},
                onOpenAttachment = {},
                onRetryMessage = {},
                onCancelTransfer = {},
                onReconnect = {},
            )
        }
    }

    @Test
    fun 会话列表显示在线与未读_点击进入会话显示未读分隔() {
        setScreen(baseState())
        composeRule.onNodeWithText("FennecTools.PC").assertIsDisplayed()
        composeRule.onNodeWithText("在线").assertIsDisplayed()
        composeRule.onNodeWithText("未读", substring = true).assertIsDisplayed()

        composeRule.onNodeWithText("FennecTools.PC").performClick()
        composeRule.onNodeWithText("在线 · 局域网 · 附件自动接收", substring = true)
            .assertIsDisplayed()
        composeRule.onNodeWithText("以下是新消息").assertIsDisplayed()
        composeRule.onNodeWithText("晚点把批注发你").assertIsDisplayed()
    }

    @Test
    fun 文件Tab展示会话附件() {
        setScreen(baseState(selected = true))
        composeRule.onNodeWithText("文件").performClick()
        composeRule.onNodeWithText("会议纪要_1124.md").assertIsDisplayed()
        composeRule.onNodeWithText("共 1 个文件").assertIsDisplayed()
    }

    @Test
    fun 空会话显示去连接入口() {
        setScreen(MessagesUiState(conversations = emptyList(), connected = false))
        composeRule.onNodeWithText("还没有消息").assertIsDisplayed()
        composeRule.onNodeWithText("去连接").assertIsDisplayed()
    }
}