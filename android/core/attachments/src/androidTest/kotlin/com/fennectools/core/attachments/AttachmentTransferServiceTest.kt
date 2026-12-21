package com.fennectools.core.attachments

import android.content.Context
import android.net.Uri
import android.os.Build
import android.provider.MediaStore
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.fennectools.core.protocol.FtMessage
import java.io.File
import java.util.concurrent.CopyOnWriteArrayList
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith

/**
 * P0-7 回归：附件引擎是进程单例，断线/取消留下的标志不得污染后续传输；
 * 接收取消必须清理 MediaStore IS_PENDING / .stpart 半成品。
 */
@RunWith(AndroidJUnit4::class)
class AttachmentTransferServiceTest {

    private val context: Context
        get() = InstrumentationRegistry.getInstrumentation().targetContext

    @Test
    fun sendWorksAfterAbort() {
        val file = File(context.cacheDir, "attachment-reset-${System.nanoTime()}.bin")
        file.writeBytes(ByteArray(4096) { it.toByte() })
        val service = AttachmentTransferService(
            context = context,
            send = { true },
            log = {},
        )
        val events = CopyOnWriteArrayList<AttachmentEvent>()
        service.addListener { events.add(it) }
        try {
            // 模拟一次断线：abort 置位的 cancelledByPeer 必须在下一次发送开始时复位。
            service.abort("test-abort")
            assertTrue(service.enqueue(AttachmentRequest(Uri.fromFile(file), messageId = 1)))
            assertTrue(
                "断线后新发送应进入 WAIT_ACCEPT，实际=$events",
                waitUntil(3_000) {
                    events.any { it.state == AttachmentState.WAIT_ACCEPT }
                },
            )
        } finally {
            service.cancelActive()
            service.abort("cleanup")
            file.delete()
        }
    }

    @Test
    fun cancelReceiveClearsPendingEntry() {
        val service = AttachmentTransferService(context = context, send = { true }, log = {})
        val events = CopyOnWriteArrayList<AttachmentEvent>()
        service.addListener { events.add(it) }
        val name = "st-cancel-${System.nanoTime()}.bin"
        try {
            service.handleFrame(
                FtMessage.MsgFileOffer(
                    messageId = 1,
                    tid = 77,
                    sentAtMs = System.currentTimeMillis(),
                    purpose = 1,
                    name = name,
                    size = 1024,
                    sha256 = ByteArray(32),
                    caption = "",
                ),
            )
            assertTrue(
                "接收应进入 RECEIVING，实际=$events",
                waitUntil(3_000) { events.any { it.state == AttachmentState.RECEIVING } },
            )
            service.cancelActive()
            assertTrue(
                "取消应发出 CANCELLED，实际=$events",
                waitUntil(2_000) { events.any { it.state == AttachmentState.CANCELLED } },
            )
            if (Build.VERSION.SDK_INT >= 29) {
                assertTrue(
                    "取消后不应残留 IS_PENDING 条目（$name）",
                    waitUntil(2_000) { !hasPendingEntryWithName(name) },
                )
            }
        } finally {
            service.cancelActive()
            service.abort("cleanup")
        }
    }

    private fun hasPendingEntryWithName(name: String): Boolean {
        val resolver = context.contentResolver
        resolver.query(
            MediaStore.Downloads.EXTERNAL_CONTENT_URI,
            arrayOf(MediaStore.MediaColumns.DISPLAY_NAME),
            "${MediaStore.MediaColumns.IS_PENDING} = 1 AND " +
                "${MediaStore.MediaColumns.DISPLAY_NAME} LIKE ?",
            arrayOf("$name%"),
            null,
        )?.use { cursor ->
            return cursor.count > 0
        }
        return false
    }

    private fun waitUntil(timeoutMs: Long, condition: () -> Boolean): Boolean {
        val deadline = System.currentTimeMillis() + timeoutMs
        while (System.currentTimeMillis() < deadline) {
            if (condition()) return true
            Thread.sleep(20)
        }
        return condition()
    }
}