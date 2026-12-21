package com.fennectools.core.storage

import androidx.room.ColumnInfo
import androidx.room.Entity
import androidx.room.ForeignKey
import androidx.room.Index
import androidx.room.PrimaryKey

@Entity(tableName = "conversations")
data class ConversationEntity(
    @PrimaryKey @ColumnInfo(name = "peer_key") val peerKey: String,
    @ColumnInfo(name = "peer_name") val peerName: String,
    @ColumnInfo(name = "last_message_at", defaultValue = "0") val lastMessageAt: Long = 0,
    @ColumnInfo(name = "unread_count", defaultValue = "0") val unreadCount: Int = 0,
)

@Entity(
    tableName = "messages",
    indices = [
        Index(value = ["peer_key", "id"], unique = true),
        Index(value = ["peer_key", "local_seq"], unique = true),
    ],
)
data class MessageEntity(
    @PrimaryKey(autoGenerate = true) @ColumnInfo(name = "row_id") val rowId: Long = 0,
    @ColumnInfo(name = "id") val id: Long,
    @ColumnInfo(name = "peer_key") val peerKey: String,
    @ColumnInfo(name = "direction") val direction: Int,
    @ColumnInfo(name = "kind") val kind: Int,
    @ColumnInfo(name = "sent_at_ms") val sentAtMs: Long,
    @ColumnInfo(name = "local_seq") val localSeq: Long,
    @ColumnInfo(name = "text") val text: String? = null,
    @ColumnInfo(name = "delivery") val delivery: Int,
    @ColumnInfo(name = "transfer") val transfer: Int = 0,
    @ColumnInfo(name = "seen") val seen: Boolean = false,
)

@Entity(
    tableName = "attachments",
    primaryKeys = ["message_peer", "message_id"],
    foreignKeys = [
        ForeignKey(
            entity = MessageEntity::class,
            parentColumns = ["peer_key", "id"],
            childColumns = ["message_peer", "message_id"],
            onDelete = ForeignKey.CASCADE,
        ),
    ],
    indices = [Index(value = ["message_peer", "transfer_id"])],
)
data class AttachmentEntity(
    @ColumnInfo(name = "message_peer") val messagePeer: String,
    @ColumnInfo(name = "message_id") val messageId: Long,
    @ColumnInfo(name = "name") val name: String,
    @ColumnInfo(name = "size") val size: Long,
    @ColumnInfo(name = "sha256") val sha256: ByteArray,
    @ColumnInfo(name = "caption") val caption: String = "",
    @ColumnInfo(name = "local_path") val localPath: String = "",
    @ColumnInfo(name = "mime") val mime: String = "",
    @ColumnInfo(name = "transfer_id") val transferId: Int = 0,
    @ColumnInfo(name = "purpose") val purpose: Int = 0,
    @ColumnInfo(name = "thumbnail_path") val thumbnailPath: String = "",
)