package com.fennectools.core.net

import org.json.JSONObject
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Test
import java.io.File
import javax.crypto.AEADBadTagException

/**
 * 局域网认证向量（与 PC 端共读 docs/protocol/lan-auth-vectors.json）：
 * PBKDF2 / HMAC 证明 / tokenKey / AES-256-GCM 封装与解封装。
 */
class LanAuthTest {

    private fun loadVectors(): JSONObject {
        var dir: File? = File(System.getProperty("user.dir") ?: ".").absoluteFile
        while (dir != null) {
            val candidate = File(dir, "docs/protocol/lan-auth-vectors.json")
            if (candidate.exists()) return JSONObject(candidate.readText(Charsets.UTF_8))
            dir = dir.parentFile
        }
        throw IllegalStateException("未找到 docs/protocol/lan-auth-vectors.json")
    }

    private fun hex(value: String): ByteArray = LanAuth.hexToBytes(value, "vector")

    @Test
    fun tokenAuth_证明向量() {
        val vector = loadVectors().getJSONArray("vectors")
            .let { arr -> (0 until arr.length()).map { arr.getJSONObject(it) } }
            .first { it.getString("name") == "token_auth" }
        val token = hex(vector.getString("tokenHex"))
        val deviceId = hex(vector.getString("deviceIdHex"))
        val nonceS = hex(vector.getString("nonceSHex"))
        val nonceC = hex(vector.getString("nonceCHex"))
        assertArrayEquals(
            hex(vector.getString("proofClientHex")),
            LanAuth.hmacProof(token, "ST-AUTH-C", nonceS, nonceC, deviceId),
        )
        assertArrayEquals(
            hex(vector.getString("proofServerHex")),
            LanAuth.hmacProof(token, "ST-AUTH-S", nonceS, nonceC, deviceId),
        )
    }

    @Test
    fun pairing_密钥证明与令牌封装向量() {
        val vector = loadVectors().getJSONArray("vectors")
            .let { arr -> (0 until arr.length()).map { arr.getJSONObject(it) } }
            .first { it.getString("name") == "pairing" }
        val code = vector.getString("code")
        val pcId = hex(vector.getString("pcIdHex"))
        val deviceId = hex(vector.getString("deviceIdHex"))
        val nonceS = hex(vector.getString("nonceSHex"))
        val nonceC = hex(vector.getString("nonceCHex"))
        val pairKey = LanAuth.pairKey(code, nonceS, nonceC)
        assertArrayEquals(hex(vector.getString("pairKeyHex")), pairKey)
        assertArrayEquals(
            hex(vector.getString("proofClientHex")),
            LanAuth.hmacProof(pairKey, "ST-PAIR-C", nonceS, nonceC, deviceId),
        )
        assertArrayEquals(
            hex(vector.getString("proofServerHex")),
            LanAuth.hmacProof(pairKey, "ST-PAIR-S", nonceS, nonceC, deviceId),
        )

        val tokenKey = LanAuth.tokenKey(pairKey, nonceS, nonceC)
        assertArrayEquals(hex(vector.getString("tokenKeyHex")), tokenKey)
        val issued = hex(vector.getString("issuedTokenHex"))
        val gcmNonce = hex(vector.getString("gcmNonceHex"))
        val wrapped = LanAuth.wrapToken(tokenKey, gcmNonce, pcId, deviceId, nonceS, nonceC, issued)
        assertArrayEquals(hex(vector.getString("wrappedTokenHex")), wrapped)
        assertArrayEquals(
            issued,
            LanAuth.unwrapToken(tokenKey, gcmNonce, pcId, deviceId, nonceS, nonceC, wrapped),
        )
    }

    @Test(expected = AEADBadTagException::class)
    fun 令牌封装AAD不符_解封失败() {
        val vector = loadVectors().getJSONArray("vectors")
            .let { arr -> (0 until arr.length()).map { arr.getJSONObject(it) } }
            .first { it.getString("name") == "pairing" }
        val code = vector.getString("code")
        val pcId = hex(vector.getString("pcIdHex"))
        val deviceId = hex(vector.getString("deviceIdHex"))
        val nonceS = hex(vector.getString("nonceSHex"))
        val nonceC = hex(vector.getString("nonceCHex"))
        val pairKey = LanAuth.pairKey(code, nonceS, nonceC)
        val tokenKey = LanAuth.tokenKey(pairKey, nonceS, nonceC)
        val gcmNonce = hex(vector.getString("gcmNonceHex"))
        val wrapped = hex(vector.getString("wrappedTokenHex"))
        val wrongPcId = pcId.copyOf().also { it[0] = (it[0].toInt() xor 0xFF).toByte() }
        LanAuth.unwrapToken(tokenKey, gcmNonce, wrongPcId, deviceId, nonceS, nonceC, wrapped)
    }

    @Test
    fun hex往返() {
        val bytes = ByteArray(16) { it.toByte() }
        assertEquals("000102030405060708090a0b0c0d0e0f", LanAuth.bytesToHex(bytes))
        assertArrayEquals(bytes, LanAuth.hexToBytes("000102030405060708090a0b0c0d0e0f", "x"))
    }
}