package com.fennectools.core.protocol

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFailsWith
import kotlin.test.assertIs
import kotlin.test.assertTrue

/** SYNC_*（0x68–0x78，协议 v2.1）编解码与边界。 */
class SyncCodecTest {
    private val rootId = "00112233445566778899aabbccddeeff"
    private val sha = ByteArray(32) { (it * 3).toByte() }

    private inline fun <reified T : FtMessage> roundTrip(message: T, seq: Int = 0x5A): T {
        val frame = FrameCodec.decode(FrameCodec.encode(message, seq))
        assertEquals(seq, frame.seq)
        return assertIs<T>(frame.message)
    }

    @Test
    fun changed往返() {
        val msg = FtMessage.SyncChanged(rootId, 0x01020304L)
        assertEquals(msg, roundTrip(msg))
    }

    @Test
    fun begin与ack往返() {
        val begin = FtMessage.SyncBegin(0x11223344, rootId, 0)
        assertEquals(begin, roundTrip(begin))
        val ack = FtMessage.SyncBeginAck(0x11223344, rootId, ProtocolConsts.Sync.BeginResult.OK, 9L)
        assertEquals(ack, roundTrip(ack))
        val denied = FtMessage.SyncBeginAck(0x11223344, rootId, ProtocolConsts.Sync.BeginResult.DENIED, 9L)
        assertEquals(denied, roundTrip(denied))
    }

    @Test
    fun manifest往返并保留分页标志() {
        val entries = listOf(
            FtMessage.SyncManifestEntry("docs/计划.md", false, 1234, 1_700_000_000_123),
            FtMessage.SyncManifestEntry("photos", true, 0, 0),
            FtMessage.SyncManifestEntry("中文/长文件名-0123456789.txt", false, 0, 0),
        )
        val msg = FtMessage.SyncManifest(
            sessionId = 7,
            generation = 3,
            seq = 2,
            total = 3,
            fin = true,
            truncated = false,
            caseCollision = true,
            entries = entries,
        )
        assertEquals(msg, roundTrip(msg))
    }

    @Test
    fun manifest空树FIN() {
        val msg = FtMessage.SyncManifest(1, 0, 0, 0, true, false, false, emptyList())
        assertEquals(msg, roundTrip(msg))
    }

    @Test
    fun hash请求与响应往返() {
        val req = FtMessage.SyncHashRequest(1, 9, listOf("a.txt", "目录/b.bin"))
        assertEquals(req, roundTrip(req))
        val resp = FtMessage.SyncHash(
            1, 9,
            listOf(FtMessage.SyncHashItem("a.txt", sha), FtMessage.SyncHashItem("目录/b.bin", ByteArray(32))),
        )
        assertEquals(resp, roundTrip(resp))
    }

    @Test
    fun mkdirDelete与结果往返() {
        val paths = listOf("a", "a/b", "a/b/c")
        assertEquals(FtMessage.SyncMkdir(1, 2, paths), roundTrip(FtMessage.SyncMkdir(1, 2, paths)))
        assertEquals(FtMessage.SyncDelete(1, 3, paths), roundTrip(FtMessage.SyncDelete(1, 3, paths)))
        val result = FtMessage.SyncOpResult(1, 3, ProtocolConsts.Sync.Op.DELETE, ProtocolConsts.Sync.OpResult.CHANGED, 2)
        assertEquals(result, roundTrip(result))
    }

    @Test
    fun pull请求开始与数据往返() {
        val req = FtMessage.SyncPullRequest(1, 0x10203040, "a/b.txt", 99, 123456789)
        assertEquals(req, roundTrip(req))
        val begin = FtMessage.SyncPullBegin(1, 0x10203040, "a/b.txt", 99, 123456789, sha, 0)
        assertEquals(begin, roundTrip(begin))
        val data = FtMessage.SyncFileData(1, 0x10203040, 0, false, ByteArray(ProtocolConsts.Sync.MAX_FILE_CHUNK_BYTES) { 7 })
        assertEquals(data, roundTrip(data))
        val fin = FtMessage.SyncFileData(1, 0x10203040, 4079, true, ByteArray(0))
        assertEquals(fin, roundTrip(fin))
    }

    @Test
    fun push接受与结果往返() {
        val push = FtMessage.SyncPushBegin(1, 8, "目录/文件.bin", 42, 1000, sha, 0)
        assertEquals(push, roundTrip(push))
        val accept = FtMessage.SyncFileAccept(1, 8, ProtocolConsts.Sync.FileAccept.CHANGED)
        assertEquals(accept, roundTrip(accept))
        val result = FtMessage.SyncFileResult(1, 8, ProtocolConsts.Sync.FileResult.HASH_MISMATCH, "SHA 不符")
        assertEquals(result, roundTrip(result))
    }

    @Test
    fun end与cancel往返() {
        val end = FtMessage.SyncEnd(1, ProtocolConsts.Sync.EndResult.DONE, 1, 2, 3, 4, 5)
        assertEquals(end, roundTrip(end))
        assertEquals(FtMessage.SyncCancel(1), roundTrip(FtMessage.SyncCancel(1)))
    }

    @Test
    fun 精确字节示例() {
        // SYNC_CHANGED: type 0x68, seq 0x01, rootId 16B + generation u32 LE
        val frame = FrameCodec.encode(
            FtMessage.SyncChanged(rootId, 0x01020304L), seq = 1,
        )
        val expected = "1400680100112233445566778899AABBCCDDEEFF04030201"
        assertEquals(expected, frame.joinToString("") { "%02X".format(it) })
    }

    @Test
    fun 路径与标志越界拒绝() {
        assertFailsWith<IllegalStateException> {
            FrameCodec.encode(FtMessage.SyncBegin(1, rootId, 1), 0)
        }
        assertFailsWith<IllegalStateException> {
            FrameCodec.encode(FtMessage.SyncManifestEntry("../x", false, 0, 0).let {
                FtMessage.SyncManifest(1, 0, 0, 1, true, false, false, listOf(it))
            }, 0)
        }
        // 空路径 / 绝对路径 / NUL
        listOf("", "/abs", "a\u0000b").forEach { bad ->
            assertFailsWith<IllegalStateException> {
                FrameCodec.encode(FtMessage.SyncMkdir(1, 1, listOf(bad)), 0)
            }
        }
        // SHA 长度
        assertFailsWith<IllegalStateException> {
            FrameCodec.encode(FtMessage.SyncPullBegin(1, 1, "a", 0, 0, ByteArray(31), 0), 0)
        }
        // 文件块上限
        assertFailsWith<IllegalStateException> {
            FrameCodec.encode(
                FtMessage.SyncFileData(1, 1, 0, true, ByteArray(ProtocolConsts.Sync.MAX_FILE_CHUNK_BYTES + 1)),
                0,
            )
        }
    }

    @Test
    fun 解码保留位与result越界() {
        // SYNC_FILE_DATA flags bit1 非 0
        val fileData = FrameCodec.encode(
            FtMessage.SyncFileData(1, 1, 0, true, byteArrayOf(0x42)), 0,
        )
        fileData[4 + 17 - 1] = 0x02 // flags 字节：header 4 + session/xfer/offset 16
        assertFailsWith<ProtocolException> { FrameCodec.decode(fileData) }

        // SYNC_FILE_ACCEPT result 5
        val accept = FrameCodec.encode(FtMessage.SyncFileAccept(1, 1, 0), 0)
        accept[4 + 8] = 5
        assertFailsWith<ProtocolException> { FrameCodec.decode(accept) }

        // SYNC_END result 4
        val end = FrameCodec.encode(FtMessage.SyncEnd(1, 0, 0, 0, 0, 0, 0), 0)
        end[4 + 4] = 4
        assertFailsWith<ProtocolException> { FrameCodec.decode(end) }
    }

    @Test
    fun folderRoot同步标志往返() {
        val root = FtMessage.FolderRoot(
            id = rootId,
            available = true,
            name = "共享",
            path = "D:/share",
            itemCount = 3,
            writable = true,
            syncReady = true,
        )
        val decoded = roundTrip(FtMessage.FolderSync(listOf(root)))
        assertTrue(decoded.roots.single().writable)
        assertTrue(decoded.roots.single().syncReady)
    }
}