package com.simpletouch.protocol

/**
 * 文件互传接收/发送侧文件名消毒（协议 v1.2 FILE_OFFER nameLen ≤ 255 UTF-8 字节的落地保障）。
 * 纯 JVM 无 Android 依赖；PC 端在 FileTransferManager 有同语义实现（平台非法字符集各异）。
 */
object FileNames {

    /**
     * 消毒：剥目录成分（/ 与 \），替换文件系统非法字符，按 UTF-8 字节截断到 [ProtocolConsts.FileTransfer.MAX_NAME_BYTES]；
     * 结果为空（或只剩 "." ".."）回退 "file"。
     */
    fun sanitize(raw: String): String {
        val name = raw.trim().substringAfterLast('/').substringAfterLast('\\')
        val cleaned = buildString {
            for (ch in name) append(if (ch in "/\\:*?\"<>|" || ch.code < 32) '_' else ch)
        }.trim()
        if (cleaned.isEmpty() || cleaned == "." || cleaned == "..") return "file"

        var bytes = 0
        val clamped = buildString {
            var i = 0
            while (i < cleaned.length) {
                // 按码点迭代（emoji 等增补字符是 UTF-16 代理对，按单 char 计会低估字节数）
                val charLen = if (i + 1 < cleaned.length &&
                    Character.isHighSurrogate(cleaned[i]) && Character.isLowSurrogate(cleaned[i + 1])
                ) 2 else 1
                val piece = cleaned.substring(i, i + charLen)
                val b = piece.toByteArray(Charsets.UTF_8).size
                if (bytes + b > ProtocolConsts.FileTransfer.MAX_NAME_BYTES) break
                append(piece)
                bytes += b
                i += charLen
            }
        }
        return clamped.ifEmpty { "file" }
    }
}
