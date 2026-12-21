package com.fennectools.core.protocol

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
        val frame = FrameCodec.decode(hexToBytes("1800010104000F0000001146656E6E6563546F6F6C732E4167656E74"))
        val hello = assertIs<FtMessage.Hello>(frame.message)
        assertEquals(4, hello.version)
        assertEquals(0x0F, hello.caps)
        assertEquals("FennecTools.Agent", hello.name)
        assertEquals(0x01, frame.seq)
    }

    @Test
    fun mouseMove负数增量() {
        val frame = FrameCodec.decode(hexToBytes("040010040F00E2FF"))
        val mv = assertIs<FtMessage.MouseMove>(frame.message)
        assertEquals(15, mv.dx)
        assertEquals(-30, mv.dy)
    }

    @Test
    fun text中文单帧FIN() {
        val frame = FrameCodec.decode(hexToBytes("0700210801E4BDA0E5A5BD"))
        val text = assertIs<FtMessage.Text>(frame.message)
        assertEquals(true, text.fin)
        assertEquals("你好", String(text.data, Charsets.UTF_8))
    }

    @Test
    fun 未知类型解码为Unknown且可重编码() {
        val bytes = hexToBytes("01007F012A")
        val frame = FrameCodec.decode(bytes)
        val unknown = assertIs<FtMessage.Unknown>(frame.message)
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
            val frame = FrameCodec.decode(FrameCodec.encode(FtMessage.GamepadTap(button), seq = 0x2A))
            val tap = assertIs<FtMessage.GamepadTap>(frame.message)
            assertEquals(button, tap.buttonId)
            assertEquals(0x2A, frame.seq)
        }
        // 解码越界（0x00 / 0x11）=协议异常
        assertFailsWith<ProtocolException> { FrameCodec.decode(hexToBytes("0100240100")) }
        assertFailsWith<ProtocolException> { FrameCodec.decode(hexToBytes("0100240211")) }
        // 编码越界同样拒绝（check 语义，与 HOTKEY_KEYS 编码校验同风格）
        assertFailsWith<IllegalStateException> { FrameCodec.encode(FtMessage.GamepadTap(0), 0) }
        assertFailsWith<IllegalStateException> { FrameCodec.encode(FtMessage.GamepadTap(0x11), 0) }
    }

    @Test
    fun gamepadBtn往返与值域校验() {
        // 往返：全 16 键 × down/up 双态
        (ProtocolConsts.GamepadButton.MIN..ProtocolConsts.GamepadButton.MAX).forEach { button ->
            listOf(true, false).forEach { down ->
                val frame = FrameCodec.decode(FrameCodec.encode(FtMessage.GamepadBtn(button, down), seq = 0x2B))
                val btn = assertIs<FtMessage.GamepadBtn>(frame.message)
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
        assertFailsWith<IllegalStateException> { FrameCodec.encode(FtMessage.GamepadBtn(0, true), 0) }
        assertFailsWith<IllegalStateException> { FrameCodec.encode(FtMessage.GamepadBtn(0x11, false), 0) }
    }

    @Test
    fun gamepadBtn向量字段断言() {
        val down = FrameCodec.decode(hexToBytes("020025180101"))
        val btnDown = assertIs<FtMessage.GamepadBtn>(down.message)
        assertEquals(0x01, btnDown.buttonId)
        assertEquals(true, btnDown.down)
        val up = FrameCodec.decode(hexToBytes("020025190C00"))
        val btnUp = assertIs<FtMessage.GamepadBtn>(up.message)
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
            val frame = FrameCodec.decode(FrameCodec.encode(FtMessage.GamepadAxis(x, y), seq = 0x2C))
            val axis = assertIs<FtMessage.GamepadAxis>(frame.message)
            assertEquals(x, axis.x)
            assertEquals(y, axis.y)
            assertEquals(0x2C, frame.seq)
        }
    }

    @Test
    fun gamepadAxis向量字段断言() {
        val center = FrameCodec.decode(hexToBytes("0400261A00000000"))
        val axisCenter = assertIs<FtMessage.GamepadAxis>(center.message)
        assertEquals(0, axisCenter.x)
        assertEquals(0, axisCenter.y)
        val ne = FrameCodec.decode(hexToBytes("0400261B825A825A"))
        val axisNe = assertIs<FtMessage.GamepadAxis>(ne.message)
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

    @Test
    fun clipboardImage往返_单帧与分帧() {
        val pngHead = hexToBytes("89504E470D0A1A0A")
        val pngTail = hexToBytes("49454E44AE426082")
        listOf(
            FtMessage.ClipboardImage(id = 1, total = 8, fin = true, data = pngHead),
            FtMessage.ClipboardImage(id = 2, total = 16, fin = false, data = pngHead),
            FtMessage.ClipboardImage(id = 2, total = 16, fin = true, data = pngTail),
            FtMessage.ClipboardImage(id = Int.MAX_VALUE, total = ProtocolConsts.ClipboardImage.MAX_TOTAL_BYTES, fin = true, data = pngHead),
        ).forEach { msg ->
            val frame = FrameCodec.decode(FrameCodec.encode(msg, seq = 0x3A))
            val decoded = assertIs<FtMessage.ClipboardImage>(frame.message)
            assertEquals(msg, decoded) // equals 已含 id/total/fin/data
            assertEquals(0x3A, frame.seq)
        }
    }

    @Test
    fun clipboardImage向量字段断言() {
        val single = FrameCodec.decode(hexToBytes("11003B3A01000000080000000189504E470D0A1A0A"))
        val one = assertIs<FtMessage.ClipboardImage>(single.message)
        assertEquals(1, one.id)
        assertEquals(8, one.total)
        assertTrue(one.fin)
        assertTrue(one.data.contentEquals(hexToBytes("89504E470D0A1A0A")))

        val first = FrameCodec.decode(hexToBytes("11003B3B0200000010000000000000000D49484452"))
        val frag = assertIs<FtMessage.ClipboardImage>(first.message)
        assertEquals(2, frag.id)
        assertEquals(16, frag.total)
        assertTrue(!frag.fin)

        val ack = FrameCodec.decode(hexToBytes("05003C3D0100000000"))
        val ackMsg = assertIs<FtMessage.ClipboardImageAck>(ack.message)
        assertEquals(1, ackMsg.id)
        assertEquals(0, ackMsg.result)
    }

    @Test
    fun clipboardImage值域校验() {
        // total 越界（0 / >4MiB）=协议异常
        assertFailsWith<ProtocolException> {
            FrameCodec.decode(hexToBytes("09003B00060000000000000001")) // total=0
        }
        assertFailsWith<ProtocolException> {
            FrameCodec.decode(hexToBytes("09003B00060000000100400001")) // total=0x00400001 > 4MiB
        }
        // ACK result 越界
        assertFailsWith<ProtocolException> { FrameCodec.decode(hexToBytes("05003C100100000005")) }
        // 编码越界同样拒绝
        assertFailsWith<IllegalStateException> {
            FrameCodec.encode(FtMessage.ClipboardImage(1, 0, true, ByteArray(1)), 0)
        }
        assertFailsWith<IllegalStateException> {
            FrameCodec.encode(FtMessage.ClipboardImageAck(1, 5), 0)
        }
        // 单帧数据超上限（4088B）拒绝
        val tooBig = ByteArray(ProtocolConsts.ClipboardImage.MAX_CHUNK_DATA_BYTES + 1)
        assertFailsWith<IllegalStateException> { FrameCodec.encode(FtMessage.ClipboardImage(1, 8, true, tooBig), 0) }
    }

    @Test
    fun capsBit11掩码往返() {
        // bit11 独立位：旧握手掩码不含 → false；置位 → true（0x1FF 与 0x800 正交）
        assertTrue(!Capabilities.fromMask(0x7FF).clipboardImage)
        assertTrue(Capabilities.fromMask(0x800).clipboardImage)
        assertTrue(Capabilities.fromMask(0xFFFF).clipboardImage)
        val caps = Capabilities(textInject = true, clipboard = true, macros = true, consumer = true, clipboardImage = true)
        assertEquals(0x80F, caps.toMask())
    }

    // ---------- CLIPBOARD_PASTE（0.31.0，协议 v1.9） ----------

    @Test
    fun clipboardPaste往返_文本与图片() {
        val cases = listOf(
            FtMessage.ClipboardPaste(1, ProtocolConsts.ClipboardPaste.KIND_TEXT, 6, true, "你好".toByteArray()),
            FtMessage.ClipboardPaste(2, ProtocolConsts.ClipboardPaste.KIND_TEXT, 6, false, "你".toByteArray()),
            FtMessage.ClipboardPaste(2, ProtocolConsts.ClipboardPaste.KIND_TEXT, 6, true, "好".toByteArray()),
            FtMessage.ClipboardPaste(3, ProtocolConsts.ClipboardPaste.KIND_IMAGE, 8, true, hexToBytes("89504E470D0A1A0A")),
            FtMessage.ClipboardPaste(
                Int.MAX_VALUE, ProtocolConsts.ClipboardPaste.KIND_IMAGE,
                ProtocolConsts.ClipboardPaste.MAX_IMAGE_BYTES, true, byteArrayOf(0x89.toByte()),
            ),
        )
        cases.forEach { msg ->
            val frame = FrameCodec.decode(FrameCodec.encode(msg, seq = 0x2B))
            val decoded = assertIs<FtMessage.ClipboardPaste>(frame.message)
            assertEquals(msg, decoded) // equals 含 id/kind/total/fin/data
            assertEquals(0x2B, frame.seq)
        }
        for (result in 0..4) {
            val ack = FrameCodec.decode(FrameCodec.encode(FtMessage.ClipboardPasteAck(7, result), 0))
            val decoded = assertIs<FtMessage.ClipboardPasteAck>(ack.message)
            assertEquals(7, decoded.id)
            assertEquals(result, decoded.result)
        }
    }

    @Test
    fun clipboardPaste向量字段断言() {
        val single = FrameCodec.decode(hexToBytes("10003D2B01000000010600000001E4BDA0E5A5BD"))
        val one = assertIs<FtMessage.ClipboardPaste>(single.message)
        assertEquals(1, one.id)
        assertEquals(ProtocolConsts.ClipboardPaste.KIND_TEXT, one.kind)
        assertEquals(6, one.total)
        assertTrue(one.fin)
        assertTrue(one.data.contentEquals("你好".toByteArray()))

        val first = FrameCodec.decode(hexToBytes("0D003D2C02000000010600000000E4BDA0"))
        val frag = assertIs<FtMessage.ClipboardPaste>(first.message)
        assertEquals(2, frag.id)
        assertEquals(ProtocolConsts.ClipboardPaste.KIND_TEXT, frag.kind)
        assertEquals(6, frag.total)
        assertTrue(!frag.fin)

        val image = FrameCodec.decode(hexToBytes("12003D2E0300000002080000000189504E470D0A1A0A"))
        val img = assertIs<FtMessage.ClipboardPaste>(image.message)
        assertEquals(ProtocolConsts.ClipboardPaste.KIND_IMAGE, img.kind)
        assertEquals(8, img.total)

        val ack = FrameCodec.decode(hexToBytes("05003E2F0100000000"))
        val ackMsg = assertIs<FtMessage.ClipboardPasteAck>(ack.message)
        assertEquals(1, ackMsg.id)
        assertEquals(ProtocolConsts.ClipboardPaste.Result.OK, ackMsg.result)
    }

    @Test
    fun clipboardPaste值域校验() {
        // 解码：id=0 / kind=3 / total=0 / 文本 total 超 512KB
        assertFailsWith<ProtocolException> {
            FrameCodec.decode(hexToBytes("0B003D0000000000010600000001E4"))
        }
        assertFailsWith<ProtocolException> {
            FrameCodec.decode(hexToBytes("0B003D0001000000030600000001E4"))
        }
        assertFailsWith<ProtocolException> {
            FrameCodec.decode(hexToBytes("0B003D0001000000010000000001E4"))
        }
        assertFailsWith<ProtocolException> {
            FrameCodec.decode(hexToBytes("0B003D0001000000010100080001E4"))
        }
        assertFailsWith<ProtocolException> {
            FrameCodec.decode(hexToBytes("05003E100100000005"))
        }
        // 编码：id=0 / kind 越界 / total 越界 / 数据块超限 / ACK result 越界
        assertFailsWith<IllegalStateException> {
            FrameCodec.encode(
                FtMessage.ClipboardPaste(0, ProtocolConsts.ClipboardPaste.KIND_TEXT, 1, true, byteArrayOf(1)), 0,
            )
        }
        assertFailsWith<IllegalStateException> {
            FrameCodec.encode(FtMessage.ClipboardPaste(1, 3, 1, true, byteArrayOf(1)), 0)
        }
        assertFailsWith<IllegalStateException> {
            FrameCodec.encode(
                FtMessage.ClipboardPaste(
                    1, ProtocolConsts.ClipboardPaste.KIND_TEXT,
                    ProtocolConsts.ClipboardPaste.MAX_TEXT_BYTES + 1, true, byteArrayOf(1),
                ), 0,
            )
        }
        assertFailsWith<IllegalStateException> {
            FrameCodec.encode(
                FtMessage.ClipboardPaste(1, ProtocolConsts.ClipboardPaste.KIND_TEXT, 1, true,
                    ByteArray(ProtocolConsts.ClipboardPaste.MAX_CHUNK_DATA_BYTES + 1)), 0,
            )
        }
        assertFailsWith<IllegalStateException> {
            FrameCodec.encode(FtMessage.ClipboardPasteAck(1, 5), 0)
        }
    }

    @Test
    fun capsBit12掩码往返() {
        assertTrue(!Capabilities.fromMask(0xFFF).clipboardPaste)
        assertTrue(Capabilities.fromMask(0x1000).clipboardPaste)
        assertTrue(Capabilities.fromMask(0xFFFF).clipboardPaste)
        val caps = Capabilities(
            textInject = true, clipboard = true, macros = true, consumer = true, clipboardPaste = true,
        )
        assertEquals(0x100F, caps.toMask())
    }

    @Test
    fun lanInfo字段断言() {
        // flags=0x03 LISTENING|PAIRING_ENABLED, port=47821, pcId, name=DESKTOP-X, 2 地址
        val frame = FrameCodec.decode(
            hexToBytes("2600513003CDBA00112233445566778899AABBCCDDEEFF094445534B544F502D5802C0A8010A0A000005")
        )
        val info = assertIs<FtMessage.LanInfo>(frame.message)
        assertEquals(0x03, info.flags)
        assertEquals(47821, info.port)
        assertEquals("00112233445566778899aabbccddeeff", info.pcId)
        assertEquals("DESKTOP-X", info.name)
        assertEquals(listOf("192.168.1.10", "10.0.0.5"), info.addresses)
    }

    @Test
    fun lanInfo未监听空地址() {
        val frame = FrameCodec.decode(
            hexToBytes("1E00513100000000112233445566778899AABBCCDDEEFF094445534B544F502D5800")
        )
        val info = assertIs<FtMessage.LanInfo>(frame.message)
        assertEquals(0, info.flags)
        assertEquals(0, info.port)
        assertTrue(info.addresses.isEmpty())
        assertEquals("DESKTOP-X", info.name)
    }

    @Test
    fun lanInfoReq往返() {
        val bytes = hexToBytes("00005232")
        val frame = FrameCodec.decode(bytes)
        assertIs<FtMessage.LanInfoRequest>(frame.message)
        assertTrue(bytes.contentEquals(FrameCodec.encode(frame.message, frame.seq)))
    }

    @Test
    fun lanInfo编码值域校验() {
        val pcId = "00112233445566778899aabbccddeeff"
        // 监听中无地址 / port=0 / 地址超上限 / 未监听带地址 → 编码错误
        assertFailsWith<IllegalStateException> {
            FrameCodec.encode(FtMessage.LanInfo(0x01, 47821, pcId, "A", emptyList()), 0)
        }
        assertFailsWith<IllegalStateException> {
            FrameCodec.encode(
                FtMessage.LanInfo(0x01, 0, pcId, "A", listOf("192.168.1.10")), 0,
            )
        }
        assertFailsWith<IllegalStateException> {
            FrameCodec.encode(
                FtMessage.LanInfo(0x03, 47821, pcId, "A", List(5) { "192.168.1.10" }), 0,
            )
        }
        assertFailsWith<IllegalStateException> {
            FrameCodec.encode(
                FtMessage.LanInfo(0x00, 0, pcId, "A", listOf("192.168.1.10")), 0,
            )
        }
    }

    @Test
    fun capsBit15掩码往返() {
        assertTrue(!Capabilities.fromMask(0x7FFF).lan)
        assertTrue(Capabilities.fromMask(0x8000).lan)
        assertTrue(Capabilities.fromMask(0xFFFF).lan)
        val caps = Capabilities(
            textInject = false, clipboard = false, macros = false, consumer = false, lan = true,
        )
        assertEquals(0x8000, caps.toMask())
    }
}
