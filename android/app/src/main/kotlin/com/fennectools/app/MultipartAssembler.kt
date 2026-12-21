package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import java.io.ByteArrayOutputStream

/**
 * 按 id 分组的分帧字节累积器（S1 起点；替代 SessionController 内 TASKBAR/TILE/FOLDER_THUMB
 * 三套重复缓冲逻辑）。
 *
 * - 追加在链路读线程，断线清理（reset）可能来自主线程；三个方法加锁保证 clear 不与写并发
 * - [maxBytes] 为单 id 累积上限；超限即丢弃该 id 的缓冲，防止异常对端无界涨内存
 * - [expectedTotal]（可选）用于 TILE 这类带 total 的分帧协议：FIN 时长度不符按丢弃处理
 */
class MultipartAssembler(private val maxBytes: Int) {

    sealed interface Result {
        /** 尚未收齐，缓冲保留。 */
        data object Pending : Result

        /** FIN 且长度合法，返回完整字节；缓冲已移除。 */
        class Complete(val bytes: ByteArray) : Result

        /** 超限/total 不符，缓冲已丢弃；调用方负责日志与重试策略。 */
        data object Dropped : Result
    }

    private val buffers = HashMap<String, ByteArrayOutputStream>()

    @Synchronized
    fun append(
        id: String,
        data: ByteArray,
        fin: Boolean,
        expectedTotal: Int? = null,
    ): Result {
        if (expectedTotal != null && (expectedTotal < 0 || expectedTotal > maxBytes)) {
            buffers.remove(id)
            return Result.Dropped
        }
        val buffer = buffers.getOrPut(id) { ByteArrayOutputStream() }
        if (buffer.size() + data.size > maxBytes) {
            buffers.remove(id)
            return Result.Dropped
        }
        // 带 total 的协议：提前发现超出声明长度，立即丢弃（不等 FIN）。
        if (expectedTotal != null && buffer.size() + data.size > expectedTotal) {
            buffers.remove(id)
            return Result.Dropped
        }
        buffer.write(data)
        if (!fin) return Result.Pending

        val bytes = buffer.toByteArray()
        buffers.remove(id)
        if (expectedTotal != null && bytes.size != expectedTotal) {
            return Result.Dropped
        }
        return Result.Complete(bytes)
    }

    /** 主动丢弃某个 id（例如对端发 ERROR 帧）。 */
    @Synchronized
    fun remove(id: String) {
        buffers.remove(id)
    }

    /** 会话切换/断线时清空所有半包，避免跨会话污染。 */
    @Synchronized
    fun reset() {
        buffers.clear()
    }
}