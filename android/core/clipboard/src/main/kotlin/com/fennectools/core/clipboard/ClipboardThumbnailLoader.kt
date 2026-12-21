package com.fennectools.core.clipboard

/**
 * 缩略图解码器（可替换：androidTest 注入内存图，避免依赖真实文件）。
 * 默认实现按 inSampleSize 采样解码，避免大图 OOM。
 */
object ThumbnailLoader {
    var load: (path: String?, sampleSize: Int) -> android.graphics.Bitmap? = ::decodeSampled
}

/** 默认解码实现：[sampleSize]=目标边长像素（0=不采样）。 */
private fun decodeSampled(path: String?, sampleSize: Int): android.graphics.Bitmap? {
    if (path == null) return null
    return runCatching {
        val bounds = android.graphics.BitmapFactory.Options().apply { inJustDecodeBounds = true }
        android.graphics.BitmapFactory.decodeFile(path, bounds)
        if (bounds.outWidth <= 0 || bounds.outHeight <= 0) return null
        var scale = 1
        if (sampleSize > 0) {
            while (bounds.outWidth / (scale * 2) >= sampleSize &&
                bounds.outHeight / (scale * 2) >= sampleSize
            ) {
                scale *= 2
            }
        }
        android.graphics.BitmapFactory.decodeFile(
            path,
            android.graphics.BitmapFactory.Options().apply { inSampleSize = scale },
        )
    }.getOrNull()
}