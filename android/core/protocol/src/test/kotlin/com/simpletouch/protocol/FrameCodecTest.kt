package com.simpletouch.protocol

import java.io.File
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertIs
import kotlin.test.assertFailsWith
import kotlin.test.assertTrue
import org.json.JSONArray
import org.json.JSONObject

class FrameCodecTest {

    private data class VectorCase(val name: String, val desc: String, val bytes: ByteArray)

    /** 从仓库根向上查找 docs/protocol/test-vectors.json（与 PC 端共用同一向量源）。 */
    private fun loadVectors(): List<VectorCase> {
        var dir: File? = File(System.getProperty("user.dir")).absoluteFile
        while (dir != null) {
            val candidate = File(dir, "docs/protocol/test-vectors.json")
            if (candidate.exists()) {
                val root = JSONObject(candidate.readText(Charsets.UTF_8))
                val arr: JSONArray = root.getJSONArray("vectors")
                return (0 until arr.length()).map { i ->
                    val el = arr.getJSONObject(i)
                    VectorCase(el.getString("name"), el.getString("desc"), hexToBytes(el.getString("hex")))
                }
            }
            dir = dir.parentFile
        }
        throw IllegalStateException("未找到 docs/protocol/test-vectors.json（自 ${System.getProperty("user.dir")} 向上查找）")
    }

    private fun hexToBytes(hex: String): ByteArray =
        ByteArray(hex.length / 2) { i ->
            ((Character.digit(hex[i * 2], 16) shl 4) + Character.digit(hex[i * 2 + 1], 16)).toByte()
        }

    /** 核心断言：解码 → 以相同 seq 重编码 → 与向量逐字节一致（双向证明编解码器符合规范）。 */
    @Test
    fun 向量解码与重编码逐字节一致() {
        loadVectors().forEach { v ->
            val frame = FrameCodec.decode(v.bytes)
            val reEncoded = FrameCodec.encode(frame.message, frame.seq)
            assertTrue(v.bytes.contentEquals(reEncoded), "向量 ${v.name} 往返不一致: ${reEncoded.joinToString("") { "%02X".format(it) }}")
        }
    }

    @Test
    fun hello字段断言() {
        val frame = FrameCodec.decode(hexToBytes("1800010101000F0000001153696D706C65546F7563682E4167656E74"))
        val hello = assertIs<StMessage.Hello>(frame.message)
        assertEquals(1, hello.version)
        assertEquals(0x0F, hello.caps)
        assertEquals("SimpleTouch.Agent", hello.name)
        assertEquals(0x01, frame.seq)
    }

    @Test
    fun mouseMove负数增量() {
        val frame = FrameCodec.decode(hexToBytes("040010040F00E2FF"))
        val mv = assertIs<StMessage.MouseMove>(frame.message)
        assertEquals(15, mv.dx)
        assertEquals(-30, mv.dy)
    }

    @Test
    fun text中文单帧FIN() {
        val frame = FrameCodec.decode(hexToBytes("0700210801E4BDA0E5A5BD"))
        val text = assertIs<StMessage.Text>(frame.message)
        assertEquals(true, text.fin)
        assertEquals("你好", String(text.data, Charsets.UTF_8))
    }

    @Test
    fun 未知类型解码为Unknown且可重编码() {
        val bytes = hexToBytes("01007F012A")
        val frame = FrameCodec.decode(bytes)
        val unknown = assertIs<StMessage.Unknown>(frame.message)
        assertEquals(0x7F, unknown.type)
        assertTrue(bytes.contentEquals(FrameCodec.encode(unknown, frame.seq)))
    }

    @Test
    fun 截断帧抛ProtocolException() {
        assertFailsWith<ProtocolException> { FrameCodec.decode(hexToBytes("080040")) }
    }

    @Test
    fun gamepadTap往返与值域校验() {
        // 往返：1..16 全值域
        (ProtocolConsts.GamepadButton.MIN..ProtocolConsts.GamepadButton.MAX).forEach { button ->
            val frame = FrameCodec.decode(FrameCodec.encode(StMessage.GamepadTap(button), seq = 0x2A))
            val tap = assertIs<StMessage.GamepadTap>(frame.message)
            assertEquals(button, tap.buttonId)
            assertEquals(0x2A, frame.seq)
        }
        // 解码越界（0x00 / 0x11）=协议异常
        assertFailsWith<ProtocolException> { FrameCodec.decode(hexToBytes("0100240100")) }
        assertFailsWith<ProtocolException> { FrameCodec.decode(hexToBytes("0100240211")) }
        // 编码越界同样拒绝（check 语义，与 HOTKEY_KEYS 编码校验同风格）
        assertFailsWith<IllegalStateException> { FrameCodec.encode(StMessage.GamepadTap(0), 0) }
        assertFailsWith<IllegalStateException> { FrameCodec.encode(StMessage.GamepadTap(0x11), 0) }
    }

    @Test
    fun gamepadBtn往返与值域校验() {
        // 往返：全 16 键 × down/up 双态
        (ProtocolConsts.GamepadButton.MIN..ProtocolConsts.GamepadButton.MAX).forEach { button ->
            listOf(true, false).forEach { down ->
                val frame = FrameCodec.decode(FrameCodec.encode(StMessage.GamepadBtn(button, down), seq = 0x2B))
                val btn = assertIs<StMessage.GamepadBtn>(frame.message)
                assertEquals(button, btn.buttonId)
                assertEquals(down, btn.down)
                assertEquals(0x2B, frame.seq)
            }
        }
        // 解码越界：button 0x00/0x11、down 非 0/1 =协议异常
        assertFailsWith<ProtocolException> { FrameCodec.decode(hexToBytes("020025200001")) }
        assertFailsWith<ProtocolException> { FrameCodec.decode(hexToBytes("020025201101")) }
        assertFailsWith<ProtocolException> { FrameCodec.decode(hexToBytes("020025210102")) }
        // 编码越界同样拒绝
        assertFailsWith<IllegalStateException> { FrameCodec.encode(StMessage.GamepadBtn(0, true), 0) }
        assertFailsWith<IllegalStateException> { FrameCodec.encode(StMessage.GamepadBtn(0x11, false), 0) }
    }

    @Test
    fun gamepadBtn向量字段断言() {
        val down = FrameCodec.decode(hexToBytes("020025180101"))
        val btnDown = assertIs<StMessage.GamepadBtn>(down.message)
        assertEquals(0x01, btnDown.buttonId)
        assertEquals(true, btnDown.down)
        val up = FrameCodec.decode(hexToBytes("020025190C00"))
        val btnUp = assertIs<StMessage.GamepadBtn>(up.message)
        assertEquals(0x0C, btnUp.buttonId)
        assertEquals(false, btnUp.down)
    }

    @Test
    fun capsBit7掩码往返() {
        val caps = Capabilities(textInject = true, clipboard = true, macros = true, consumer = true)
        assertEquals(0x0F, caps.toMask())
        // bit7 独立位：旧握手掩码不含 → false；置位 → true
        assertTrue(!Capabilities.fromMask(0x0F).gamepadBtn)
        assertTrue(Capabilities.fromMask(0x8F).gamepadBtn)
        assertEquals(0x8F, caps.copy(gamepadBtn = true).toMask())
    }

    @Test
    fun gamepadAxis往返_端值与零() {
        listOf(
            0 to 0,
            32767 to 0,
            0 to 32767,
            -32768 to 0,
            0 to -32768,
            23170 to 23170,
            -23170 to -23170,
        ).forEach { (x, y) ->
            val frame = FrameCodec.decode(FrameCodec.encode(StMessage.GamepadAxis(x, y), seq = 0x2C))
            val axis = assertIs<StMessage.GamepadAxis>(frame.message)
            assertEquals(x, axis.x)
            assertEquals(y, axis.y)
            assertEquals(0x2C, frame.seq)
        }
    }

    @Test
    fun gamepadAxis向量字段断言() {
        val center = FrameCodec.decode(hexToBytes("0400261A00000000"))
        val axisCenter = assertIs<StMessage.GamepadAxis>(center.message)
        assertEquals(0, axisCenter.x)
        assertEquals(0, axisCenter.y)
        val ne = FrameCodec.decode(hexToBytes("0400261B825A825A"))
        val axisNe = assertIs<StMessage.GamepadAxis>(ne.message)
        assertEquals(23170, axisNe.x)
        assertEquals(23170, axisNe.y)
    }

    @Test
    fun capsBit8掩码往返() {
        // bit8 独立位：旧握手掩码不含 → false；置位 → true（0x1FF=0xFF|0x100）
        assertTrue(!Capabilities.fromMask(0xFF).gamepadAxis)
        assertTrue(Capabilities.fromMask(0x1FF).gamepadAxis)
        val caps = Capabilities(textInject = true, clipboard = true, macros = true, consumer = true, gamepadAxis = true)
        assertEquals(0x10F, caps.toMask())
    }
}
