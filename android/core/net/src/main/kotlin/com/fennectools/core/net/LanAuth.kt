package com.fennectools.core.net

import com.fennectools.core.protocol.ProtocolConsts
import java.io.EOFException
import java.io.InputStream
import java.io.OutputStream
import java.security.GeneralSecurityException
import java.security.MessageDigest
import java.security.SecureRandom
import javax.crypto.Cipher
import javax.crypto.Mac
import javax.crypto.SecretKeyFactory
import javax.crypto.spec.GCMParameterSpec
import javax.crypto.spec.PBEKeySpec
import javax.crypto.spec.SecretKeySpec

/** 局域网认证失败（手机侧）：code 对应 docs/protocol.md §1.1。 */
class LanAuthException(val code: Int, message: String) : Exception(message)

/** 局域网认证凭据：有 token 走令牌认证，否则用配对码走首次配对。 */
data class LanCredentials(val token: ByteArray? = null, val pairingCode: String? = null)

/** 认证成功结果（P3 用 tokenIssued/token 落盘配对）。 */
data class LanClientAuthResult(
    val pcId: String,
    val pcName: String,
    val tokenIssued: Boolean,
    val token: ByteArray?,
)

/**
 * 局域网 TCP 认证前导（手机 = Client，协议 v1.12/0.37.0，docs/protocol.md §1.1）。
 * HMAC-SHA256 / PBKDF2-HMAC-SHA256(120000) / AES-256-GCM；与 PC 端共用
 * docs/protocol/lan-auth-vectors.json。
 */
object LanAuth {
    private const val HMAC_ALGORITHM = "HmacSHA256"
    private const val PBKDF2_ALGORITHM = "PBKDF2WithHmacSHA256"
    private const val AES_TRANSFORMATION = "AES/GCM/NoPadding"

    fun hexToBytes(hex: String, what: String): ByteArray {
        require(hex.length % 2 == 0) { "$what 必须是偶数位 hex" }
        return ByteArray(hex.length / 2) { i ->
            val hi = Character.digit(hex[i * 2], 16)
            val lo = Character.digit(hex[i * 2 + 1], 16)
            require(hi >= 0 && lo >= 0) { "$what 含非法 hex 字符" }
            ((hi shl 4) or lo).toByte()
        }
    }

    fun bytesToHex(bytes: ByteArray): String {
        val sb = StringBuilder(bytes.size * 2)
        for (b in bytes) {
            sb.append(HEX[(b.toInt() shr 4) and 0x0F])
            sb.append(HEX[b.toInt() and 0x0F])
        }
        return sb.toString()
    }

    /** PBKDF2-HMAC-SHA256(UTF8(code), nonceS||nonceC, 120000, 32)。 */
    fun pairKey(code: String, nonceS: ByteArray, nonceC: ByteArray): ByteArray {
        val spec = PBEKeySpec(
            code.toCharArray(),
            concat(nonceS, nonceC),
            ProtocolConsts.Lan.PAIRING_PBKDF2_ITERATIONS,
            256,
        )
        try {
            val factory = SecretKeyFactory.getInstance(PBKDF2_ALGORITHM)
            return factory.generateSecret(spec).encoded
        } finally {
            spec.clearPassword()
        }
    }

    /** HMAC-SHA256(key, domain || nonceS || nonceC || deviceId)。 */
    fun hmacProof(key: ByteArray, domain: String, nonceS: ByteArray, nonceC: ByteArray, deviceId: ByteArray): ByteArray =
        hmac(key, domain.toByteArray(Charsets.US_ASCII), nonceS, nonceC, deviceId)

    /** HMAC-SHA256(pairKey, "FT-TOKEN-KEY" || nonceS || nonceC)。 */
    fun tokenKey(pairKey: ByteArray, nonceS: ByteArray, nonceC: ByteArray): ByteArray =
        hmac(pairKey, "FT-TOKEN-KEY".toByteArray(Charsets.US_ASCII), nonceS, nonceC)

    /** AES-256-GCM 封装令牌（32B 密文 + 16B tag = 48B）。 */
    fun wrapToken(
        tokenKey: ByteArray,
        gcmNonce: ByteArray,
        pcId: ByteArray,
        deviceId: ByteArray,
        nonceS: ByteArray,
        nonceC: ByteArray,
        token: ByteArray,
    ): ByteArray {
        require(token.size == 32) { "令牌必须 32 字节" }
        val aad = concat("FT-TOKEN".toByteArray(Charsets.US_ASCII), pcId, deviceId, nonceS, nonceC)
        val cipher = Cipher.getInstance(AES_TRANSFORMATION)
        cipher.init(
            Cipher.ENCRYPT_MODE,
            SecretKeySpec(tokenKey, "AES"),
            GCMParameterSpec(128, gcmNonce),
        )
        cipher.updateAAD(aad)
        return cipher.doFinal(token)
    }

    /** AES-256-GCM 解封装令牌；tag 校验失败抛 [GeneralSecurityException]。 */
    fun unwrapToken(
        tokenKey: ByteArray,
        gcmNonce: ByteArray,
        pcId: ByteArray,
        deviceId: ByteArray,
        nonceS: ByteArray,
        nonceC: ByteArray,
        wrapped: ByteArray,
    ): ByteArray {
        require(wrapped.size == 48) { "封装令牌必须 48 字节" }
        val aad = concat("FT-TOKEN".toByteArray(Charsets.US_ASCII), pcId, deviceId, nonceS, nonceC)
        val cipher = Cipher.getInstance(AES_TRANSFORMATION)
        cipher.init(
            Cipher.DECRYPT_MODE,
            SecretKeySpec(tokenKey, "AES"),
            GCMParameterSpec(128, gcmNonce),
        )
        cipher.updateAAD(aad)
        return cipher.doFinal(wrapped)
    }

    /**
     * 客户端认证前导：读 ServerHello → 发 ClientAuth（令牌/配对）→ 读 ServerResult。
     * 失败抛 [LanAuthException]（code 同协议 §1.1）；成功返回对端 pcId/名称与（配对时）新令牌。
     */
    fun clientHandshake(
        input: InputStream,
        output: OutputStream,
        credentials: LanCredentials,
        deviceId: ByteArray,
        deviceName: String,
        expectedPcId: String? = null,
    ): LanClientAuthResult {
        require(deviceId.size == ProtocolConsts.Lan.DEVICE_ID_BYTES) {
            "deviceId 必须 ${ProtocolConsts.Lan.DEVICE_ID_BYTES} 字节"
        }
        val deviceNameBytes = deviceName.toByteArray(Charsets.UTF_8)
        require(deviceNameBytes.size <= ProtocolConsts.Lan.MAX_NAME_BYTES) {
            "设备名称超过 ${ProtocolConsts.Lan.MAX_NAME_BYTES} 字节"
        }

        val serverMagic = readExactly(input, 4)
        if (!serverMagic.contentEquals(INFO_MAGIC)) {
            throw LanAuthException(ProtocolConsts.Lan.AuthError.PROTOCOL, "ServerHello magic 非法")
        }
        val ver = readExactly(input, 1)[0].toInt() and 0xFF
        if (ver != ProtocolConsts.Lan.PREFACE_VERSION) {
            throw LanAuthException(ProtocolConsts.Lan.AuthError.PROTOCOL, "不支持的认证前导版本 $ver")
        }
        val flags = readExactly(input, 1)[0].toInt() and 0xFF
        if (flags and ProtocolConsts.Lan.FLAG_PAIRING_ENABLED.inv() != 0) {
            throw LanAuthException(ProtocolConsts.Lan.AuthError.PROTOCOL, "ServerHello flags 保留位非 0")
        }
        val pcId = readExactly(input, ProtocolConsts.Lan.PC_ID_BYTES)
        val nonceS = readExactly(input, 16)
        val pcName = readName(input).first
        val pcIdHex = bytesToHex(pcId)
        if (!expectedPcId.isNullOrEmpty() && !expectedPcId.equals(pcIdHex, ignoreCase = true)) {
            throw LanAuthException(ProtocolConsts.Lan.AuthError.AUTH_FAILED, "PC 身份与已配对记录不一致")
        }

        val token = credentials.token
        val mode = when {
            token != null -> {
                require(token.size == 32) { "设备令牌必须 32 字节" }
                ProtocolConsts.Lan.MODE_TOKEN
            }
            !credentials.pairingCode.isNullOrEmpty() -> ProtocolConsts.Lan.MODE_PAIRING
            else -> throw LanAuthException(ProtocolConsts.Lan.AuthError.AUTH_FAILED, "缺少配对码/令牌")
        }

        val nonceC = ByteArray(16).also { SecureRandom().nextBytes(it) }
        val key = if (mode == ProtocolConsts.Lan.MODE_TOKEN) {
            token!!
        } else {
            pairKey(credentials.pairingCode!!, nonceS, nonceC)
        }
        val domain = if (mode == ProtocolConsts.Lan.MODE_TOKEN) "FT-AUTH-C" else "FT-PAIR-C"
        val proof = hmacProof(key, domain, nonceS, nonceC, deviceId)
        write(
            output,
            concat(
                INFO_MAGIC,
                byteArrayOf(mode.toByte()),
                nonceC,
                deviceId,
                byteArrayOf(deviceNameBytes.size.toByte()),
                deviceNameBytes,
                proof,
            ),
        )

        val resultMagic = readExactly(input, 4)
        if (resultMagic.contentEquals(ERROR_MAGIC)) {
            val code = readExactly(input, 1)[0].toInt() and 0xFF
            throw LanAuthException(code, "PC 拒绝认证（code=$code）")
        }
        if (!resultMagic.contentEquals(INFO_MAGIC)) {
            throw LanAuthException(ProtocolConsts.Lan.AuthError.PROTOCOL, "ServerResult magic 非法")
        }
        val resultFlags = readExactly(input, 1)[0].toInt() and 0xFF
        if (resultFlags and 0x01.inv() != 0) {
            throw LanAuthException(ProtocolConsts.Lan.AuthError.PROTOCOL, "ServerResult flags 保留位非 0")
        }
        val proofS = readExactly(input, 32)
        val expectedS = hmacProof(
            key,
            if (mode == ProtocolConsts.Lan.MODE_TOKEN) "FT-AUTH-S" else "FT-PAIR-S",
            nonceS,
            nonceC,
            deviceId,
        )
        if (!MessageDigest.isEqual(expectedS, proofS)) {
            throw LanAuthException(ProtocolConsts.Lan.AuthError.AUTH_FAILED, "PC 认证证明不匹配")
        }

        var issued: ByteArray? = null
        if (resultFlags and 0x01 != 0) {
            if (mode != ProtocolConsts.Lan.MODE_PAIRING) {
                throw LanAuthException(ProtocolConsts.Lan.AuthError.PROTOCOL, "令牌认证不应下发新令牌")
            }
            val gcmNonce = readExactly(input, 12)
            val wrapped = readExactly(input, 48)
            val tokenKeyBytes = tokenKey(key, nonceS, nonceC)
            issued = try {
                unwrapToken(tokenKeyBytes, gcmNonce, pcId, deviceId, nonceS, nonceC, wrapped)
            } catch (e: GeneralSecurityException) {
                throw LanAuthException(ProtocolConsts.Lan.AuthError.AUTH_FAILED, "令牌解封装失败")
            }
        }
        return LanClientAuthResult(
            pcId = pcIdHex,
            pcName = pcName,
            tokenIssued = issued != null,
            token = issued,
        )
    }

    // ---------- 流读写 / 密码学小件 ----------

    private fun hmac(key: ByteArray, vararg parts: ByteArray): ByteArray {
        val mac = Mac.getInstance(HMAC_ALGORITHM)
        mac.init(SecretKeySpec(key, HMAC_ALGORITHM))
        parts.forEach { mac.update(it) }
        return mac.doFinal()
    }

    private fun readExactly(input: InputStream, count: Int): ByteArray {
        val buffer = ByteArray(count)
        var total = 0
        while (total < count) {
            val n = input.read(buffer, total, count - total)
            if (n < 0) throw EOFException("认证前导流提前结束")
            total += n
        }
        return buffer
    }

    private fun readName(input: InputStream): Pair<String, ByteArray> {
        val len = readExactly(input, 1)[0].toInt() and 0xFF
        if (len > ProtocolConsts.Lan.MAX_NAME_BYTES) {
            throw LanAuthException(
                ProtocolConsts.Lan.AuthError.PROTOCOL,
                "名称长度 $len 超过 ${ProtocolConsts.Lan.MAX_NAME_BYTES}",
            )
        }
        val bytes = readExactly(input, len)
        return String(bytes, Charsets.UTF_8) to bytes
    }

    private fun write(output: OutputStream, bytes: ByteArray) {
        output.write(bytes)
        output.flush()
    }

    private fun concat(vararg parts: ByteArray): ByteArray {
        val total = parts.sumOf { it.size }
        val out = ByteArray(total)
        var offset = 0
        for (part in parts) {
            part.copyInto(out, offset)
            offset += part.size
        }
        return out
    }

    private val INFO_MAGIC = ProtocolConsts.Lan.INFO_MAGIC.toByteArray(Charsets.US_ASCII)
    private val ERROR_MAGIC = ProtocolConsts.Lan.ERROR_MAGIC.toByteArray(Charsets.US_ASCII)
    private val HEX = "0123456789abcdef".toCharArray()
}