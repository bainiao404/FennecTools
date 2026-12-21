package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import com.fennectools.core.protocol.FtMessage
import com.fennectools.core.transport.LinkConnection
import java.util.concurrent.Executors
import java.util.concurrent.RejectedExecutionException

/**
 * S1：会话单一发送出口。
 *
 * - `queue = null`：调用线程直接阻塞写（触摸板/剪贴板/音频/麦克风/附件等既有背压语义）
 * - [Queue.FOLDER]/[Queue.SYNC]：单线程保序队列（主线程/Composition 触发的低频请求，
 *   避免 NetworkOnMainThread；两类各自独立，互不阻塞）
 *
 * 只负责"把消息交给当前链路"；链路仲裁/重连仍由 [SessionController] 负责。
 */
class SessionFrameSender(
    private val link: () -> LinkConnection?,
    private val log: (String) -> Unit,
) {
    enum class Queue { FOLDER, SYNC, CLIPBOARD }

    private val folderQueue = Executors.newSingleThreadExecutor { runnable ->
        Thread(runnable, "simpletouch-folder-send").apply { isDaemon = true }
    }
    private val syncQueue = Executors.newSingleThreadExecutor { runnable ->
        Thread(runnable, "simpletouch-sync-send").apply { isDaemon = true }
    }
    private val clipboardQueue = Executors.newSingleThreadExecutor { runnable ->
        Thread(runnable, "simpletouch-clipboard-send").apply { isDaemon = true }
    }

    fun send(message: FtMessage, queue: Queue? = null): Boolean {
        val active = link() ?: return false
        if (queue == null) {
            return try {
                active.send(message)
                true
            } catch (e: Exception) {
                log("${message.javaClass.simpleName} 发送失败: ${e.message}")
                false
            }
        }
        val executor = when (queue) {
            Queue.FOLDER -> folderQueue
            Queue.SYNC -> syncQueue
            Queue.CLIPBOARD -> clipboardQueue
        }
        return try {
            executor.execute {
                try {
                    active.send(message)
                } catch (e: Exception) {
                    log("${message.javaClass.simpleName} 发送失败: ${e.message}")
                }
            }
            true
        } catch (_: RejectedExecutionException) {
            false
        }
    }
}