package com.fennectools.feature.messages

import com.fennectools.core.chat.*

import com.fennectools.core.message.ChatMessage
import com.fennectools.core.message.DeliveryState
import com.fennectools.core.message.MessageDirection
import com.fennectools.core.message.MessageKind
import java.time.LocalDate
import java.time.ZoneId
import java.time.ZonedDateTime
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/** 时间线纯模型（0.46.0）：日期标签/会话时间/5 分钟分组/未读分隔。 */
class MessageTimelineTest {
    private val zone = ZoneId.of("UTC")
    private val now = ZonedDateTime.of(2026, 12, 4, 12, 0, 0, 0, zone)
        .toInstant().toEpochMilli()
    private val today = LocalDate.of(2026, 12, 4)

    private fun at(day: Int, hour: Int, minute: Int): Long =
        ZonedDateTime.of(2026, 12, day, hour, minute, 0, 0, zone)
            .toInstant().toEpochMilli()

    private fun message(
        id: Long,
        sentAt: Long,
        direction: MessageDirection = MessageDirection.IN,
        text: String = "m$id",
    ) = ChatMessage(
        id = id,
        peerKey = "pc",
        direction = direction,
        kind = MessageKind.TEXT,
        sentAtMs = sentAt,
        text = text,
        delivery = DeliveryState.DELIVERED,
    )

    @Test
    fun `日期标签_今天昨天同年跨年`() {
        assertEquals("今天", MessageTimeline.dayLabel(today, today))
        assertEquals("昨天", MessageTimeline.dayLabel(today.minusDays(1), today))
        assertEquals("11月24日", MessageTimeline.dayLabel(LocalDate.of(2026, 11, 24), today))
        assertEquals(
            "2025年11月24日",
            MessageTimeline.dayLabel(LocalDate.of(2025, 11, 24), today),
        )
    }

    @Test
    fun `会话时间_今天HHmm_昨天_同年MMdd_跨年`() {
        assertEquals("09:05", MessageTimeline.conversationTimeLabel(at(4, 9, 5), now, zone))
        assertEquals("昨天", MessageTimeline.conversationTimeLabel(at(3, 18, 20), now, zone))
        assertEquals(
            "11-22",
            MessageTimeline.conversationTimeLabel(
                ZonedDateTime.of(2026, 11, 22, 18, 20, 0, 0, zone)
                    .toInstant().toEpochMilli(),
                now,
                zone,
            ),
        )
        assertEquals(
            "2025-11-24",
            MessageTimeline.conversationTimeLabel(
                ZonedDateTime.of(2025, 11, 24, 18, 20, 0, 0, zone)
                    .toInstant().toEpochMilli(),
                now,
                zone,
            ),
        )
        assertEquals("", MessageTimeline.conversationTimeLabel(0, now, zone))
    }

    @Test
    fun `分组_同方向5分钟内合并_换向或超时断开`() {
        val entries = MessageTimeline.build(
            messages = listOf(
                message(1, at(4, 9, 0), MessageDirection.IN),
                message(2, at(4, 9, 3), MessageDirection.IN),
                message(3, at(4, 9, 9), MessageDirection.IN),
                message(4, at(4, 9, 10), MessageDirection.OUT),
                message(5, at(4, 9, 12), MessageDirection.OUT),
            ),
            unreadCountOnOpen = 0,
            nowMs = now,
            zone = zone,
        )
        val items = entries.filterIsInstance<TimelineEntry.Item>()
        assertEquals(5, items.size)
        assertFalse(items[0].grouped)
        assertTrue(items[1].grouped)
        assertFalse(items[2].grouped) // 距上一条 6 分钟
        assertFalse(items[3].grouped) // 方向切换
        assertTrue(items[4].grouped)
    }

    @Test
    fun `未读分隔_插在最后N条之前`() {
        val entries = MessageTimeline.build(
            messages = listOf(
                message(1, at(3, 18, 20)),
                message(2, at(3, 18, 22), MessageDirection.OUT),
                message(3, at(4, 9, 41), MessageDirection.OUT),
                message(4, at(4, 9, 45)),
            ),
            unreadCountOnOpen = 2,
            nowMs = now,
            zone = zone,
        )
        val unreadIndex = entries.indexOf(TimelineEntry.Unread)
        assertTrue(unreadIndex > 0)
        val before = entries.take(unreadIndex).filterIsInstance<TimelineEntry.Item>()
            .last().message.id
        val after = entries[unreadIndex + 1] as TimelineEntry.Item
        assertEquals(2L, before)
        assertEquals(3L, after.message.id)
        // 未读分隔后不再套用分组间距
        assertFalse(after.grouped)
    }

    @Test
    fun `未读分隔_全部未读时在首条消息前_空列表不产生分隔`() {
        val all = MessageTimeline.build(
            messages = listOf(message(1, at(4, 9, 0))),
            unreadCountOnOpen = 1,
            nowMs = now,
            zone = zone,
        )
        assertEquals(TimelineEntry.Unread, all[1])
        assertEquals(1L, (all[2] as TimelineEntry.Item).message.id)

        assertTrue(
            MessageTimeline.build(emptyList(), unreadCountOnOpen = 3, nowMs = now, zone = zone)
                .isEmpty(),
        )
    }

    @Test
    fun `跨天日期分隔_每条消息归属正确`() {
        val entries = MessageTimeline.build(
            messages = listOf(
                message(1, at(3, 23, 59)),
                message(2, at(4, 0, 1)),
            ),
            unreadCountOnOpen = 0,
            nowMs = now,
            zone = zone,
        )
        val days = entries.filterIsInstance<TimelineEntry.Day>()
        assertEquals(listOf("昨天", "今天"), days.map { it.label })
    }
}