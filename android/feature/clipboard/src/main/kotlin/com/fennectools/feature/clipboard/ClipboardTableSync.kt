package com.fennectools.feature.clipboard

import com.fennectools.core.protocol.ProtocolConsts
import com.fennectools.core.protocol.FtMessage
import java.util.ArrayDeque
import java.util.LinkedHashMap
import java.util.LinkedHashSet

/**
 * 协议 v3 双表同步（安卓端）。安卓表是源表，PC 表是镜像。
 *
 * 所有方法都在主线程调用（SessionPipeline 把 0x80–0x8E 帧 post 到主线程）。
 * 发送回调走 SessionFrameSender.CLIPBOARD 单线程队列，避免阻塞主线程/读线程。
 */
class ClipboardTableSync(
    private val store: ClipboardTableStore,
    private val send: (FtMessage) -> Boolean,
    private val sourcePin: (Long, Boolean) -> Boolean,
    private val sourceRemove: (Long) -> Boolean,
    private val sourceClear: () -> Boolean,
    private val writeEntryToClipboard: (Int, Long) -> Boolean,
    private val onMirrorChanged: () -> Unit,
    private val onOperationResult: (Int, Int, Int) -> Unit,
) {
    private val localTable = ProtocolConsts.ClipboardTable.TABLE_ANDROID
    private val remoteTable = ProtocolConsts.ClipboardTable.TABLE_PC

    var attached = false
        private set

    private var nextReqId = 1
    private var snapshotRevision = 0L
    private var snapshotTotal = 0
    private val snapshotPages = LinkedHashMap<Int, List<ClipboardTableStore.Entry>>()
    private var snapshotCount = 0
    private var snapshotInFlight = false
    private var deltaAfterSnapshot = false

    private val contentNeeded = LinkedHashSet<Long>()
    private val contentQueue = ArrayDeque<ContentRequest>()
    private var contentInflight = false
    private var contentReqId = 0
    private val incomingItems = HashMap<Int, IncomingItem>()
    private val pendingRequests = HashMap<Int, ContentRequest>()

    private val incomingContents = HashMap<Int, IncomingBlob>()
    private val incomingImports = HashMap<Int, IncomingImport>()
    private val deferred = LinkedHashMap<String, DeferredAction>()
    private val pendingImports = HashSet<Int>()
    private var importFailed = false
    private var importCallback: ((Boolean) -> Unit)? = null

    private data class ContentRequest(
        val table: Int,
        val id: Long,
        val kind: Int,
        val sha256: ByteArray,
    )

    private data class IncomingItem(
        val table: Int,
        val id: Long,
        val kind: Int,
        val total: Int,
        val sha256: ByteArray,
        val data: java.io.ByteArrayOutputStream = java.io.ByteArrayOutputStream(),
    )

    private data class IncomingBlob(
        val kind: Int,
        val total: Int,
        val data: java.io.ByteArrayOutputStream = java.io.ByteArrayOutputStream(),
    )

    private data class IncomingImport(
        val kind: Int,
        val createdAtMs: Long,
        val total: Int,
        val sha256: ByteArray,
        val data: java.io.ByteArrayOutputStream = java.io.ByteArrayOutputStream(),
    )

    private data class DeferredAction(
        val kind: Int, // 1=APPLY_ENTRY 2=PASTE_BY_ENTRY
        val table: Int,
        val id: Long,
        val reqId: Int,
        val flags: Int = 0,
    )

    fun attach() {
        attached = false
        snapshotRevision = 0
        snapshotTotal = 0
        snapshotPages.clear()
        snapshotCount = 0
        snapshotInFlight = false
        deltaAfterSnapshot = false
        contentNeeded.clear()
        contentQueue.clear()
        contentInflight = false
        contentReqId = 0
        incomingItems.clear()
        pendingRequests.clear()
        incomingContents.clear()
        incomingImports.clear()
        deferred.clear()
        pendingImports.clear()
        importFailed = false
        nextReqId = 1
        attached = true
        sendSnapshot()
        requestSnapshot()
    }

    fun detach() {
        attached = false
        snapshotPages.clear()
        snapshotInFlight = false
        contentNeeded.clear()
        contentQueue.clear()
        contentInflight = false
        contentReqId = 0
        incomingItems.clear()
        pendingRequests.clear()
        incomingContents.clear()
        incomingImports.clear()
        deferred.clear()
        pendingImports.clear()
        importCallback = null
    }

    /** 旧 v1 安卓历史一次性导入 PC 表；全部 ACK 成功后回调 true。 */
    fun importLegacy(
        entries: List<ClipboardLegacyHistory.Entry>,
        onFinished: (Boolean) -> Unit,
    ) {
        if (!attached || entries.isEmpty()) return
        importCallback = onFinished
        importFailed = false
        for (entry in entries) {
            val digest = ClipboardTableStore.hashContent(entry.content)
            val total = entry.content.size
            val chunkSize = ProtocolConsts.ClipboardTable.IMPORT_CHUNK_DATA_BYTES
            val reqId = nextRequestId()
            pendingImports.add(reqId)
            var offset = 0
            while (offset < total) {
                val end = minOf(offset + chunkSize, total)
                val ok = send(
                    FtMessage.ClipboardTableImport(
                        reqId = reqId,
                        kind = entry.kind,
                        createdAtMs = entry.createdAtMs,
                        total = total,
                        sha256 = digest,
                        fin = end == total,
                        data = entry.content.copyOfRange(offset, end),
                    ),
                )
                if (!ok) {
                    importFailed = true
                    pendingImports.remove(reqId)
                    break
                }
                offset = end
            }
        }
        if (pendingImports.isEmpty()) {
            importCallback?.invoke(!importFailed)
            importCallback = null
        }
    }

    fun handle(message: FtMessage) {
        if (!attached) return
        when (message) {
            is FtMessage.ClipboardTableSnapshot -> handleSnapshot(message)
            is FtMessage.ClipboardTableDelta -> handleDelta(message)
            is FtMessage.ClipboardTableItemRequest -> handleItemRequest(message)
            is FtMessage.ClipboardTableItem -> handleItem(message)
            is FtMessage.ClipboardTableItemAck -> Unit
            is FtMessage.ClipboardTableOp -> handleOp(message)
            is FtMessage.ClipboardTableResult -> onOperationResult(message.table, message.action, message.result)
            is FtMessage.ClipboardApplyEntry -> handleApplyEntry(message)
            is FtMessage.ClipboardApplyResult -> onOperationResult(message.table, 0, message.result)
            is FtMessage.ClipboardContentResult -> onOperationResult(remoteTable, 0, message.result)
            is FtMessage.ClipboardTableImportResult -> handleImportResult(message)
            is FtMessage.ClipboardPasteResult -> onOperationResult(message.table, 0, message.result)
            is FtMessage.ClipboardPasteByEntry,
            is FtMessage.ClipboardApplyContent,
            is FtMessage.ClipboardTableImport -> Unit // phone → PC only
            else -> Unit
        }
    }

    // ---------------- source-side changes ----------------

    fun publishAdd(id: Long, deduped: Boolean, evicted: List<Long>) {
        if (!attached) return
        val entry = store.find(localTable, id) ?: return
        val revision = store.revision(localTable)
        send(
            FtMessage.ClipboardTableDelta(
                table = localTable,
                revision = revision,
                action = if (deduped) ProtocolConsts.ClipboardTable.DeltaAction.UPDATE
                else ProtocolConsts.ClipboardTable.DeltaAction.ADD,
                id = id,
                entry = toProtocol(entry),
            ),
        )
        for (removed in evicted) {
            send(
                FtMessage.ClipboardTableDelta(
                    localTable,
                    revision,
                    ProtocolConsts.ClipboardTable.DeltaAction.REMOVE,
                    removed,
                    null,
                ),
            )
        }
    }

    fun publishPin(id: Long, pinned: Boolean) {
        if (!attached) return
        val entry = store.find(localTable, id) ?: return
        send(
            FtMessage.ClipboardTableDelta(
                localTable,
                store.revision(localTable),
                if (pinned) ProtocolConsts.ClipboardTable.DeltaAction.PIN
                else ProtocolConsts.ClipboardTable.DeltaAction.UNPIN,
                id,
                toProtocol(entry),
            ),
        )
    }

    fun publishRemove(id: Long) {
        if (!attached) return
        send(
            FtMessage.ClipboardTableDelta(
                localTable, store.revision(localTable),
                ProtocolConsts.ClipboardTable.DeltaAction.REMOVE, id, null,
            ),
        )
    }

    fun publishClear() {
        if (!attached) return
        send(
            FtMessage.ClipboardTableDelta(
                localTable, store.revision(localTable),
                ProtocolConsts.ClipboardTable.DeltaAction.CLEAR, 0, null,
            ),
        )
    }

    // ---------------- UI requests ----------------

    fun requestPin(table: Int, id: Long, pinned: Boolean): Boolean {
        if (!attached) return false
        send(
            FtMessage.ClipboardTableOp(
                nextRequestId(), table,
                if (pinned) ProtocolConsts.ClipboardTable.OpAction.PIN
                else ProtocolConsts.ClipboardTable.OpAction.UNPIN,
                id,
            ),
        )
        return true
    }

    fun requestDelete(table: Int, id: Long): Boolean {
        if (!attached) return false
        send(
            FtMessage.ClipboardTableOp(
                nextRequestId(), table, ProtocolConsts.ClipboardTable.OpAction.REMOVE, id,
            ),
        )
        return true
    }

    fun requestClear(table: Int): Boolean {
        if (!attached) return false
        send(
            FtMessage.ClipboardTableOp(
                nextRequestId(), table, ProtocolConsts.ClipboardTable.OpAction.CLEAR, 0,
            ),
        )
        return true
    }

    fun requestSnapshot(table: Int = remoteTable): Boolean {
        if (!attached) return false
        send(
            FtMessage.ClipboardTableOp(
                nextRequestId(), table, ProtocolConsts.ClipboardTable.OpAction.SYNC_REQ, 0,
            ),
        )
        return true
    }

    fun requestPasteByEntry(table: Int, id: Long, flags: Int = 0): Boolean {
        if (!attached) return false
        val reqId = nextRequestId()
        if (store.hasContent(table, id)) {
            return send(FtMessage.ClipboardPasteByEntry(reqId, table, id, flags))
        }
        val entry = store.find(table, id) ?: return false
        val key = keyOf(table, id)
        deferred[key] = DeferredAction(2, table, id, reqId, flags)
        requestContent(ContentRequest(table, id, entry.kind, entry.sha256))
        return true
    }

    // ---------------- inbound ----------------

    private fun handleSnapshot(message: FtMessage.ClipboardTableSnapshot) {
        if (message.table != remoteTable) return
        if (message.total !in 0..ProtocolConsts.ClipboardTable.MAX_ENTRIES) return
        if (message.entries.size > ProtocolConsts.ClipboardTable.MAX_ENTRIES_PER_SNAPSHOT) return
        val localRevision = store.revision(remoteTable)
        if (message.revision < localRevision && snapshotTotal == 0) return
        if (message.total == 0) {
            if (message.revision >= localRevision) {
                store.replaceMirror(remoteTable, message.revision, emptyList())
                onMirrorChanged()
            }
            return
        }
        if (snapshotTotal != message.total || snapshotRevision != message.revision) {
            snapshotPages.clear()
            snapshotCount = 0
            snapshotRevision = message.revision
            snapshotTotal = message.total
        }
        if (snapshotPages.containsKey(message.start)) return
        if (message.start < 0 || message.start + message.entries.size > message.total) return
        snapshotPages[message.start] = message.entries.map { fromProtocol(it) }
        snapshotCount += message.entries.size
        if (snapshotCount >= snapshotTotal) {
            applySnapshot()
        }
    }

    private fun applySnapshot() {
        val entries = ArrayList<ClipboardTableStore.Entry>(snapshotTotal)
        var expected = 0
        for ((start, page) in snapshotPages) {
            if (start != expected) return
            entries.addAll(page)
            expected += page.size
        }
        if (entries.size != snapshotTotal) return
        store.replaceMirror(remoteTable, snapshotRevision, entries)
        snapshotPages.clear()
        snapshotCount = 0
        snapshotInFlight = false
        onMirrorChanged()
        if (deltaAfterSnapshot) {
            deltaAfterSnapshot = false
            requestSnapshot()
        } else {
            queueMissingContent()
            requestNextContent()
        }
    }

    private fun handleDelta(message: FtMessage.ClipboardTableDelta) {
        if (message.table != remoteTable) return
        val localRevision = store.revision(remoteTable)
        if (message.revision < localRevision) return
        if (localRevision > 0 && message.revision > localRevision + 1) {
            requestSnapshot()
            return
        }
        if (snapshotInFlight) {
            if (message.revision > snapshotRevision) deltaAfterSnapshot = true
            return
        }
        val meta = message.entry?.let { fromProtocol(it) }
        var needSnapshot = false
        val applied = store.applyMirrorDelta(
            remoteTable, message.revision, message.action, message.id, meta,
        ) { needSnapshot = it }
        if (!applied) {
            requestSnapshot()
            return
        }
        if (needSnapshot) {
            requestSnapshot()
        } else {
            onMirrorChanged()
            if (meta != null) {
                queueMissingContent()
                requestNextContent()
            }
        }
    }


    private fun handleImportResult(message: FtMessage.ClipboardTableImportResult) {
        if (!pendingImports.remove(message.reqId)) return
        if (message.result != ProtocolConsts.ClipboardTable.Result.OK) importFailed = true
        onOperationResult(remoteTable, 0, message.result)
        if (pendingImports.isEmpty()) {
            importCallback?.invoke(!importFailed)
            importCallback = null
        }
    }

    private fun handleItemRequest(message: FtMessage.ClipboardTableItemRequest) {
        if (message.table != localTable) {
            send(itemError(message.reqId, message.table, message.id))
            return
        }
        val entry = store.find(localTable, message.id)
        if (entry == null || !store.hasContent(localTable, message.id) ||
            !entry.sha256.contentEquals(message.sha256)
        ) {
            send(itemError(message.reqId, localTable, message.id))
            return
        }
        val content = store.contentOf(localTable, message.id)
        if (content == null) {
            send(itemError(message.reqId, localTable, message.id))
            return
        }
        val chunkSize = ProtocolConsts.ClipboardTable.ITEM_CHUNK_DATA_BYTES
        var offset = 0
        while (offset < content.size) {
            val end = minOf(offset + chunkSize, content.size)
            send(
                FtMessage.ClipboardTableItem(
                    reqId = message.reqId,
                    table = localTable,
                    id = entry.id,
                    kind = entry.kind,
                    total = content.size,
                    sha256 = entry.sha256,
                    fin = end == content.size,
                    error = false,
                    data = content.copyOfRange(offset, end),
                ),
            )
            offset = end
        }
    }

    private fun handleItem(message: FtMessage.ClipboardTableItem) {
        if (message.table != remoteTable) return
        val request = pendingRequests[message.reqId]
        if (request == null || request.id != message.id) {
            send(
                FtMessage.ClipboardTableItemAck(
                    message.reqId, message.table, message.id,
                    ProtocolConsts.ClipboardTable.Result.NOT_FOUND,
                ),
            )
            return
        }
        if (message.error) {
            send(
                FtMessage.ClipboardTableItemAck(
                    message.reqId, message.table, message.id,
                    ProtocolConsts.ClipboardTable.Result.NOT_FOUND,
                ),
            )
            finishContent(message.reqId, success = false)
            return
        }
        val incoming = incomingItems.getOrPut(message.reqId) {
            IncomingItem(
                remoteTable, message.id, message.kind, message.total,
                message.sha256,
            )
        }
        if (incoming.total != message.total || incoming.kind != message.kind ||
            !incoming.sha256.contentEquals(message.sha256)
        ) {
            send(
                FtMessage.ClipboardTableItemAck(
                    message.reqId, message.table, message.id,
                    ProtocolConsts.ClipboardTable.Result.DECODE_FAILED,
                ),
            )
            finishContent(message.reqId, success = false)
            return
        }
        incoming.data.write(message.data)
        if (incoming.data.size() > incoming.total) {
            send(
                FtMessage.ClipboardTableItemAck(
                    message.reqId, message.table, message.id,
                    ProtocolConsts.ClipboardTable.Result.TOO_LARGE,
                ),
            )
            finishContent(message.reqId, success = false)
            return
        }
        if (!message.fin) return
        val bytes = incoming.data.toByteArray()
        val ok = bytes.size == incoming.total &&
            ClipboardTableStore.hashContent(bytes).contentEquals(incoming.sha256) &&
            store.storeContent(remoteTable, incoming.id, bytes)
        send(
            FtMessage.ClipboardTableItemAck(
                message.reqId, message.table, message.id,
                if (ok) ProtocolConsts.ClipboardTable.Result.OK
                else ProtocolConsts.ClipboardTable.Result.DECODE_FAILED,
            ),
        )
        finishContent(message.reqId, success = ok)
        if (ok) onMirrorChanged()
    }

    private fun handleOp(message: FtMessage.ClipboardTableOp) {
        if (message.table != localTable) return
        var result = ProtocolConsts.ClipboardTable.Result.OK
        when (message.action) {
            ProtocolConsts.ClipboardTable.OpAction.PIN ->
                if (!sourcePin(message.id, true)) result = ProtocolConsts.ClipboardTable.Result.DENIED
            ProtocolConsts.ClipboardTable.OpAction.UNPIN ->
                if (!sourcePin(message.id, false)) result = ProtocolConsts.ClipboardTable.Result.NOT_FOUND
            ProtocolConsts.ClipboardTable.OpAction.REMOVE ->
                if (!sourceRemove(message.id)) result = ProtocolConsts.ClipboardTable.Result.NOT_FOUND
            ProtocolConsts.ClipboardTable.OpAction.CLEAR -> sourceClear()
            ProtocolConsts.ClipboardTable.OpAction.SYNC_REQ -> Unit
            else -> result = ProtocolConsts.ClipboardTable.Result.UNSUPPORTED
        }
        send(
            FtMessage.ClipboardTableResult(
                message.reqId, message.table, message.action, result,
                store.revision(localTable),
            ),
        )
        if (message.action == ProtocolConsts.ClipboardTable.OpAction.SYNC_REQ) {
            sendSnapshot()
        }
        onMirrorChanged()
    }

    private fun handleApplyEntry(message: FtMessage.ClipboardApplyEntry) {
        val entry = store.find(message.table, message.id)
        if (entry == null) {
            send(
                FtMessage.ClipboardApplyResult(
                    message.reqId, message.table, message.id,
                    ProtocolConsts.ClipboardTable.Result.NOT_FOUND,
                ),
            )
            return
        }
        if (store.hasContent(message.table, message.id)) {
            val ok = writeEntryToClipboard(message.table, message.id)
            send(
                FtMessage.ClipboardApplyResult(
                    message.reqId, message.table, message.id,
                    if (ok) ProtocolConsts.ClipboardTable.Result.OK
                    else ProtocolConsts.ClipboardTable.Result.NOT_FOUND,
                ),
            )
            return
        }
        deferred[keyOf(message.table, message.id)] =
            DeferredAction(1, message.table, message.id, message.reqId)
        requestContent(ContentRequest(message.table, message.id, entry.kind, entry.sha256))
    }

    // ---------------- content fetch ----------------

    private fun queueMissingContent() {
        for (entry in store.entries(remoteTable)) {
            if (!store.hasContent(remoteTable, entry.id) && !contentNeeded.contains(entry.id)) {
                contentNeeded.add(entry.id)
                contentQueue.add(ContentRequest(remoteTable, entry.id, entry.kind, entry.sha256))
            }
        }
    }

    private fun requestContent(request: ContentRequest) {
        if (store.hasContent(request.table, request.id)) {
            onContentAvailable(request.table, request.id)
            return
        }
        if (request.table == remoteTable) {
            if (contentNeeded.add(request.id)) contentQueue.add(request)
        } else {
            failDeferred(request.table, request.id)
        }
        requestNextContent()
    }

    private fun requestNextContent() {
        if (!attached || contentInflight) return
        while (contentQueue.isNotEmpty()) {
            val request = contentQueue.poll() ?: continue
            if (store.hasContent(request.table, request.id)) {
                contentNeeded.remove(request.id)
                onContentAvailable(request.table, request.id)
                continue
            }
            val reqId = nextRequestId()
            contentInflight = true
            contentReqId = reqId
            pendingRequests[reqId] = request
            if (!send(
                    FtMessage.ClipboardTableItemRequest(
                        reqId, request.table, request.id, request.kind, request.sha256, 0,
                    ),
                )
            ) {
                pendingRequests.remove(reqId)
                contentInflight = false
                contentReqId = 0
                failDeferred(request.table, request.id)
                return
            }
            return
        }
    }

    private fun finishContent(reqId: Int, success: Boolean) {
        val request = pendingRequests.remove(reqId)
        incomingItems.remove(reqId)
        contentInflight = false
        contentReqId = 0
        if (request != null) {
            contentNeeded.remove(request.id)
            if (success) onContentAvailable(request.table, request.id)
            else failDeferred(request.table, request.id)
        }
        requestNextContent()
    }

    private fun onContentAvailable(table: Int, id: Long) {
        val action = deferred.remove(keyOf(table, id)) ?: return
        when (action.kind) {
            1 -> {
                val ok = store.hasContent(table, id) && writeEntryToClipboard(table, id)
                send(
                    FtMessage.ClipboardApplyResult(
                        action.reqId, table, id,
                        if (ok) ProtocolConsts.ClipboardTable.Result.OK
                        else ProtocolConsts.ClipboardTable.Result.NOT_FOUND,
                    ),
                )
            }
            2 -> send(FtMessage.ClipboardPasteByEntry(action.reqId, table, id, action.flags))
        }
    }

    private fun failDeferred(table: Int, id: Long) {
        val action = deferred.remove(keyOf(table, id)) ?: return
        if (action.kind == 1) {
            send(
                FtMessage.ClipboardApplyResult(
                    action.reqId, table, id, ProtocolConsts.ClipboardTable.Result.NOT_FOUND,
                ),
            )
        } else {
            send(
                FtMessage.ClipboardPasteResult(
                    action.reqId, table, id, ProtocolConsts.ClipboardTable.Result.NOT_FOUND,
                ),
            )
        }
    }

    // ---------------- snapshot send ----------------

    private fun sendSnapshot() {
        val entries = store.entries(localTable)
        val revision = store.revision(localTable)
        if (entries.isEmpty()) {
            send(FtMessage.ClipboardTableSnapshot(localTable, revision, 0, 0, 0, emptyList()))
            return
        }
        val pageSize = ProtocolConsts.ClipboardTable.MAX_ENTRIES_PER_SNAPSHOT
        var start = 0
        while (start < entries.size) {
            val end = minOf(start + pageSize, entries.size)
            send(
                FtMessage.ClipboardTableSnapshot(
                    localTable, revision, start, entries.size, 0,
                    entries.subList(start, end).map { toProtocol(it) },
                ),
            )
            start = end
        }
    }

    // ---------------- helpers ----------------

    private fun toProtocol(entry: ClipboardTableStore.Entry): FtMessage.ClipboardTableEntry =
        FtMessage.ClipboardTableEntry(
            id = entry.id,
            kind = entry.kind,
            flags = if (entry.pinned) ProtocolConsts.ClipboardTable.ENTRY_FLAG_PINNED else 0,
            createdAtMs = entry.createdAtMs,
            sizeBytes = entry.sizeBytes,
            width = entry.width,
            height = entry.height,
            sha256 = entry.sha256,
            preview = entry.preview,
        )

    private fun fromProtocol(message: FtMessage.ClipboardTableEntry): ClipboardTableStore.Entry =
        ClipboardTableStore.Entry(
            id = message.id,
            kind = message.kind,
            pinned = message.flags and ProtocolConsts.ClipboardTable.ENTRY_FLAG_PINNED != 0,
            createdAtMs = message.createdAtMs,
            sizeBytes = message.sizeBytes,
            width = message.width,
            height = message.height,
            sha256 = message.sha256,
            preview = message.preview,
            content = null,
        )

    private fun itemError(reqId: Int, table: Int, id: Long): FtMessage =
        FtMessage.ClipboardTableItem(
            reqId, table, id, ProtocolConsts.ClipboardTable.KIND_TEXT, 0,
            ByteArray(32), fin = true, error = true, data = ByteArray(0),
        )

    private fun nextRequestId(): Int {
        if (nextReqId == 0) nextReqId = 1
        return nextReqId++
    }

    private fun keyOf(table: Int, id: Long): String = "$table:$id"
}