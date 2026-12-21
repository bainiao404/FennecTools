package com.simpletouch.feature.clipboard

import android.graphics.Bitmap
import android.util.LruCache
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.produceState
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

/**
 * 剪贴板图片缩略图缓存：按内容版本（路径 + 时间 + 字节数）而不是 id 缓存，
 * 同 id 内容被去重更新后不会继续显示旧图。
 *
 * 解码仍通过 [ThumbnailLoader]（androidTest 可注入内存图）；真正解码放 IO 线程，
 * 由 [rememberClipboardThumbnail] 在组合外用 produceState 驱动。
 */
object ClipboardThumbnails {
    private const val CACHE_BYTES = 16 * 1024 * 1024

    private val cache = object : LruCache<String, ImageBitmap>(CACHE_BYTES) {
        override fun sizeOf(key: String, value: ImageBitmap): Int =
            value.width * value.height * 4
    }

    fun cacheKey(item: ClipboardItem, targetPx: Int): String =
        "${item.imagePath}|${item.receivedAtMs}|${item.byteSize}|$targetPx"

    fun cached(item: ClipboardItem, targetPx: Int): ImageBitmap? =
        cache.get(cacheKey(item, targetPx))

    suspend fun load(item: ClipboardItem, targetPx: Int = 192): ImageBitmap? {
        val key = cacheKey(item, targetPx)
        cache.get(key)?.let { return it }
        val bitmap: Bitmap? = withContext(Dispatchers.IO) {
            ThumbnailLoader.load(item.imagePath, targetPx)
        }
        return bitmap?.asImageBitmap()?.also { cache.put(key, it) }
    }

    fun clear() {
        cache.evictAll()
    }
}

/** 组合内异步读取缩略图；缓存命中时首帧即可显示。 */
@Suppress("ProduceStateDoesNotAssignValue") // false positive: value is assigned below
@Composable
fun rememberClipboardThumbnail(item: ClipboardItem, targetPx: Int = 192): ImageBitmap? {
    val key = ClipboardThumbnails.cacheKey(item, targetPx)
    val state by produceState(
        initialValue = ClipboardThumbnails.cached(item, targetPx),
        key1 = key,
        key2 = targetPx,
    ) {
        value = value ?: ClipboardThumbnails.load(item, targetPx)
    }
    return state
}