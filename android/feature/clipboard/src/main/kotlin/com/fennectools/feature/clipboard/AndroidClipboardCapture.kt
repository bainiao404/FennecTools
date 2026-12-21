package com.fennectools.feature.clipboard

import android.content.ClipboardManager
import android.content.Context
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.net.Uri
import android.os.Handler
import java.io.ByteArrayOutputStream
import java.util.concurrent.Executors

/**
 * 安卓系统剪贴板前台采集（协议 v3）。
 *
 * Android 10+ 禁止后台读取剪贴板，因此只在 App RESUMED 时注册
 * [ClipboardManager.OnPrimaryClipChangedListener]，并在进入前台时补读一次当前内容。
 * 文本与图片都写入「安卓表」；图片统一转 PNG（与协议/缓存格式一致）。
 */
class AndroidClipboardCapture(
    private val context: Context,
    private val mainHandler: Handler,
    private val log: (String) -> Unit,
    private val onText: (ByteArray) -> Unit,
    private val onImage: (ByteArray, Int, Int) -> Unit,
) {
    companion object {
        private const val MAX_TEXT_BYTES = 512 * 1024
        private const val MAX_IMAGE_BYTES = 4 * 1024 * 1024
    }

    var enabledProvider: () -> Boolean = { true }

    private val clipboard = context.getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager
    private val ioExecutor = Executors.newSingleThreadExecutor { r ->
        Thread(r, "simpletouch-clipboard-capture").apply { isDaemon = true }
    }

    private var foreground = false
    private var registered = false

    private val listener = ClipboardManager.OnPrimaryClipChangedListener { captureCurrent() }

    fun setForeground(value: Boolean) {
        if (foreground == value) return
        foreground = value
        if (value) {
            if (!registered) {
                clipboard.addPrimaryClipChangedListener(listener)
                registered = true
            }
            captureCurrent()
        } else if (registered) {
            clipboard.removePrimaryClipChangedListener(listener)
            registered = false
        }
    }

    fun captureCurrent() {
        if (!foreground || !enabledProvider()) return
        val clip = clipboard.primaryClip ?: return
        if (clip.itemCount == 0) return
        val item = clip.getItemAt(0)
        val text = item.text?.toString()
        if (!text.isNullOrEmpty()) {
            val bytes = text.toByteArray(Charsets.UTF_8)
            if (bytes.size in 1..MAX_TEXT_BYTES) mainHandler.post { onText(bytes) }
            return
        }
        val uri = item.uri ?: return
        ioExecutor.execute {
            val png = readImagePng(uri) ?: return@execute
            mainHandler.post { onImage(png.first, png.second, png.third) }
        }
    }

    private fun readImagePng(uri: Uri): Triple<ByteArray, Int, Int>? {
        return runCatching {
            val bounds = BitmapFactory.Options().apply { inJustDecodeBounds = true }
            context.contentResolver.openInputStream(uri)?.use {
                BitmapFactory.decodeStream(it, null, bounds)
            } ?: return null
            if (bounds.outWidth <= 0 || bounds.outHeight <= 0) return null
            var sample = 1
            while (bounds.outWidth / sample > 4096 || bounds.outHeight / sample > 4096 ||
                (bounds.outWidth.toLong() / sample) * (bounds.outHeight.toLong() / sample) >
                16L * 1024L * 1024L
            ) {
                sample *= 2
            }
            val options = BitmapFactory.Options().apply { inSampleSize = sample }
            val bitmap = context.contentResolver.openInputStream(uri)?.use {
                BitmapFactory.decodeStream(it, null, options)
            } ?: return null
            val out = ByteArrayOutputStream()
            bitmap.compress(Bitmap.CompressFormat.PNG, 100, out)
            val png = out.toByteArray()
            bitmap.recycle()
            if (png.size > MAX_IMAGE_BYTES) {
                log("剪贴板图片超过 4 MiB，已忽略")
                return null
            }
            Triple(png, bounds.outWidth / sample, bounds.outHeight / sample)
        }.onFailure { log("读取剪贴板图片失败: ${it.message}") }.getOrNull()
    }

    fun shutdown() {
        setForeground(false)
        ioExecutor.shutdownNow()
    }
}