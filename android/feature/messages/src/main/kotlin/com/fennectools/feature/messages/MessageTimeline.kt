package com.fennectools.feature.messages

import com.fennectools.core.chat.*

import com.fennectools.core.message.ChatMessage
import com.fennectools.core.message.MessageDirection
import java.time.Instant
import java.time.LocalDate
import java.time.ZoneId
import java.time.format.DateTimeFormatter
import java.util.Locale

/**
 * 消息时间线纯模型（0.46.0 消息页）。
 *
 * 输入为「旧→新」消息列表；输出按日期分隔、未读分隔与分组标记展开的条目列表。
 * 保持无 Compose / Android 依赖，便于 JVM 单测（日期标签、未读边界、5 分钟分组）。
 */
sealed interface TimelineEntry {
    /** 日期分隔（今天/昨天/日期胶囊）。 */
    data class Day(val label: String, val date: LocalDate) : TimelineEntry

    /** 一条消息；[grouped] 表示与上一条同方向且间隔 ≤5 分钟，渲染时收紧间距。 */
    data class Item(val message: ChatMessage, val grouped: Boolean) : TimelineEntry

    /** 「以下是新消息」分隔。 */
    data object Unread : TimelineEntry
}

object MessageTimeline {
    /** 同方向连续消息的组内最大间隔（参考稿 §3.2）。 */
    const val GROUP_GAP_MS = 5 * 60 * 1000L

    private val clockFormatter = DateTimeFormatter.ofPattern("HH:mm", Locale.getDefault())

    /**
     * @param messages 旧→新；调用方只需保证顺序。
     * @param unreadCountOnOpen 进入会话时的未读数快照（markSeen 后仍保留分隔线）。
     */
    fun build(
        messages: List<ChatMessage>,
        unreadCountOnOpen: Int,
        nowMs: Long,
        zone: ZoneId = ZoneId.systemDefault(),
    ): List<TimelineEntry> {
        if (messages.isEmpty()) return emptyList()
        val today = Instant.ofEpochMilli(nowMs).atZone(zone).toLocalDate()
        val boundary = messages.size - unreadCountOnOpen.coerceIn(0, messages.size)
        val entries = ArrayList<TimelineEntry>(messages.size + 4)
        var previous: ChatMessage? = null
        var previousDate: LocalDate? = null
        var groupBroken = true
        messages.forEachIndexed { index, message ->
            val date = Instant.ofEpochMilli(message.sentAtMs).atZone(zone).toLocalDate()
            if (date != previousDate) {
                entries += TimelineEntry.Day(dayLabel(date, today), date)
                previousDate = date
                previous = null
                groupBroken = true
            }
            if (index == boundary && unreadCountOnOpen > 0) {
                entries += TimelineEntry.Unread
                groupBroken = true
            }
            val prev = previous
            val grouped = !groupBroken && prev != null &&
                prev.direction == message.direction &&
                message.sentAtMs >= prev.sentAtMs &&
                message.sentAtMs - prev.sentAtMs <= GROUP_GAP_MS
            entries += TimelineEntry.Item(message, grouped)
            previous = message
            groupBroken = false
        }
        return entries
    }

    /** 今天/昨天/M月d日/yyyy年M月d日。 */
    fun dayLabel(date: LocalDate, today: LocalDate): String = when {
        date == today -> "今天"
        date == today.minusDays(1) -> "昨天"
        date.year == today.year -> "${date.monthValue}月${date.dayOfMonth}日"
        else -> "${date.year}年${date.monthValue}月${date.dayOfMonth}日"
    }

    /** 气泡元信息时间（HH:mm）。 */
    fun clockLabel(sentAtMs: Long, zone: ZoneId = ZoneId.systemDefault()): String =
        clockFormatter.format(Instant.ofEpochMilli(sentAtMs).atZone(zone))

    /** 会话列表时间：今天 HH:mm / 昨天 / 同年 MM-dd / 更早 yyyy-MM-dd。 */
    fun conversationTimeLabel(
        sentAtMs: Long,
        nowMs: Long,
        zone: ZoneId = ZoneId.systemDefault(),
    ): String {
        if (sentAtMs <= 0) return ""
        val date = Instant.ofEpochMilli(sentAtMs).atZone(zone).toLocalDate()
        val today = Instant.ofEpochMilli(nowMs).atZone(zone).toLocalDate()
        return when {
            date == today -> clockLabel(sentAtMs, zone)
            date == today.minusDays(1) -> "昨天"
            date.year == today.year ->
                String.format(Locale.getDefault(), "%02d-%02d", date.monthValue, date.dayOfMonth)
            else -> String.format(
                Locale.getDefault(),
                "%04d-%02d-%02d",
                date.year,
                date.monthValue,
                date.dayOfMonth,
            )
        }
    }

    /** 文件页日期小标题（今天/昨天/日期）；与气泡分隔同源。 */
    fun fileDayLabel(date: LocalDate, today: LocalDate): String = dayLabel(date, today)

    fun isIncoming(message: ChatMessage): Boolean = message.direction == MessageDirection.IN
}