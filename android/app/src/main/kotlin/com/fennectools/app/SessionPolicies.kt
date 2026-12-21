package com.fennectools.app

import kotlin.math.min

/** Pure reconnect timing policy (kept out of SessionController for JVM tests). */
object RelistenPolicy {
    const val BASE_MS = 2_000L
    const val MAX_MS = 15_000L

    fun delayMs(attempt: Int): Long {
        if (attempt <= 0) return BASE_MS
        return min(BASE_MS * attempt, MAX_MS)
    }
}

/** Why an incoming RFCOMM link was not accepted. */
enum class BluetoothAccept { ACCEPT, DEFERRED_BY_LAN, BUSY }

/** LAN-first arbitration for the single active link. */
object LanPriorityPolicy {
    fun evaluate(nowMs: Long, lanDeferUntilMs: Long, hasActiveLink: Boolean): BluetoothAccept =
        when {
            nowMs < lanDeferUntilMs -> BluetoothAccept.DEFERRED_BY_LAN
            hasActiveLink -> BluetoothAccept.BUSY
            else -> BluetoothAccept.ACCEPT
        }
}