package com.fennectools.core.net

import org.json.JSONObject
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File

/**
 * 局域网 UDP 发现（与 PC 共读 docs/protocol/lan-discovery-vectors.json）：
 * 查询/应答编解码、畸形过滤、广播地址计算、去重排序。
 */
class LanDiscoveryTest {

    private fun loadVectors(): JSONObject {
        var dir: File? = File(System.getProperty("user.dir") ?: ".").absoluteFile
        while (dir != null) {
            val candidate = File(dir, "docs/protocol/lan-discovery-vectors.json")
            if (candidate.exists()) return JSONObject(candidate.readText(Charsets.UTF_8))
            dir = dir.parentFile
        }
        throw IllegalStateException("未找到 docs/protocol/lan-discovery-vectors.json")
    }

    private fun hex(value: String): ByteArray = LanAuth.hexToBytes(value, "vector")

    private fun vector(name: String): JSONObject = loadVectors().getJSONArray("vectors")
        .let { arr -> (0 until arr.length()).map { arr.getJSONObject(it) } }
        .first { it.getString("name") == name }

    @Test
    fun query向量_解码与编码一致() {
        val bytes = hex(vector("query").getString("hex"))
        val query = LanDiscovery.decodeQuery(bytes)
        assertEquals("ffeeddccbbaa99887766554433221100", query?.deviceId)
        assertEquals("Xiaomi Pad 5 Pro", query?.name)
        assertArrayEquals(bytes, LanDiscovery.encodeQuery(query!!.deviceId, query.name))
    }

    @Test
    fun reply向量_字段与重编码一致() {
        val bytes = hex(vector("reply").getString("hex"))
        val reply = LanDiscovery.decodeReply(bytes)!!
        assertEquals("00112233445566778899aabbccddeeff", reply.pcId)
        assertEquals(47821, reply.port)
        assertEquals(0x07, reply.flags)
        assertTrue(reply.listening)
        assertTrue(reply.pairingEnabled)
        assertTrue(reply.clientKnown)
        assertEquals("DESKTOP-X", reply.name)
        assertArrayEquals(bytes, LanDiscovery.encodeReply(reply.pcId, reply.port, reply.flags, reply.name))
    }

    @Test
    fun 畸形向量_全部拒绝() {
        val arr = loadVectors().getJSONArray("vectors")
        for (i in 0 until arr.length()) {
            val item = arr.getJSONObject(i)
            if (item.getBoolean("valid")) continue
            assertNull(item.getString("name"), LanDiscovery.decodeQuery(hex(item.getString("hex"))))
        }
    }

    @Test
    fun 应答保留flags与零端口_拒绝() {
        val bytes = LanDiscovery.encodeReply("00112233445566778899aabbccddeeff", 47821, 0x07, "PC")
        val reserved = bytes.copyOf().also { it[24] = 0x08 }
        assertNull(LanDiscovery.decodeReply(reserved))

        val zeroPort = bytes.copyOf().also { it[22] = 0; it[23] = 0 }
        assertNull(LanDiscovery.decodeReply(zeroPort))

        assertTrue(
            runCatching {
                LanDiscovery.encodeReply("00112233445566778899aabbccddeeff", 47821, 0x08, "PC")
            }.isFailure,
        )
    }

    @Test
    fun 名称截断_UTF8不切断码点() {
        val clamped = LanDiscovery.clampName("汉".repeat(22)) // 66B
        assertEquals(63, clamped.size)
        assertEquals(21, String(clamped, Charsets.UTF_8).length)
    }

    @Test
    fun 子网广播地址计算() {
        assertEquals("192.168.1.255", LanDiscovery.directedBroadcast("192.168.1.10", 24))
        assertEquals("10.0.255.255", LanDiscovery.directedBroadcast("10.0.0.5", 16))
        assertEquals("172.31.255.255", LanDiscovery.directedBroadcast("172.16.5.4", 12))
        assertEquals("255.255.255.255", LanDiscovery.directedBroadcast("0.0.0.0", 0))
        assertNull(LanDiscovery.directedBroadcast("192.168.1.10", 31))
        assertNull(LanDiscovery.directedBroadcast("192.168.1.10", 32))
        assertNull(LanDiscovery.directedBroadcast("999.1.1.1", 24))
    }

    @Test
    fun 周期发现间隔_60秒() {
        assertEquals(60_000L, LanDiscovery.PERIOD_MS)
    }

    @Test
    fun 去重排序_监听优先且名称稳定() {
        val results = listOf(
            LanDiscoveredPc("03", "Zeta", "192.168.1.3", 47821, 0x00),
            LanDiscoveredPc("01", "alpha", "192.168.1.1", 47821, 0x05),
            LanDiscoveredPc("02", "Beta", "192.168.1.2", 47821, 0x01),
            LanDiscoveredPc("01", "alpha", "192.168.1.9", 47821, 0x05), // 重复 pcId 保留首个源 IP
        )
        val sorted = LanDiscovery.dedupeAndSort(results)
        assertEquals(listOf("01", "02", "03"), sorted.map { it.pcId })
        assertEquals("192.168.1.1", sorted.first().address)
        assertFalse(sorted[2].listening)
    }
}