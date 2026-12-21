package com.fennectools.core.storage

import androidx.room.Dao
import androidx.room.Insert
import androidx.room.OnConflictStrategy
import androidx.room.Query

@Dao
interface ChatDao {

    @Query("INSERT OR IGNORE INTO conversations(peer_key, peer_name) VALUES(:peerKey, :peerName)")
    fun insertConversation(peerKey: String, peerName: String)

    @Query(
        "UPDATE conversations SET peer_name=:peerName " +
            "WHERE peer_key=:peerKey AND :peerName <> ''",
    )
    fun updateConversationName(peerKey: String, peerName: String)

    @Query("SELECT * FROM conversations WHERE peer_key=:peerKey LIMIT 1")
    fun conversation(peerKey: String): ConversationEntity?

    @Query(
        "SELECT * FROM conversations ORDER BY " +
            "(unread_count > 0) DESC, unread_count DESC, last_message_at DESC, peer_key ASC",
    )
    fun conversations(): List<ConversationEntity>

    @Query(
        "SELECT EXISTS(SELECT 1 FROM messages WHERE peer_key=:peerKey AND id=:id LIMIT 1)",
    )
    fun hasMessage(peerKey: String, id: Long): Boolean

    @Query("SELECT COALESCE(MAX(local_seq), 0) + 1 FROM messages WHERE peer_key=:peerKey")
    fun nextSeq(peerKey: String): Long

    @Insert
    fun insertMessage(message: MessageEntity): Long

    @Insert(onConflict = OnConflictStrategy.REPLACE)
    fun upsertAttachment(attachment: AttachmentEntity)

    @Query(
        "UPDATE conversations SET last_message_at=MAX(last_message_at, :sentAt), " +
            "unread_count=unread_count + :unread WHERE peer_key=:peerKey",
    )
    fun touchConversation(peerKey: String, sentAt: Long, unread: Int)

    @Query("SELECT * FROM messages WHERE peer_key=:peerKey AND id=:id LIMIT 1")
    fun message(peerKey: String, id: Long): MessageEntity?

    @Query(
        "SELECT * FROM messages WHERE peer_key=:peerKey AND (:before=0 OR local_seq < :before) " +
            "ORDER BY local_seq DESC LIMIT :limit",
    )
    fun messages(peerKey: String, before: Long, limit: Int): List<MessageEntity>

    @Query("SELECT * FROM attachments WHERE message_peer=:peerKey AND message_id IN (:ids)")
    fun attachments(peerKey: String, ids: List<Long>): List<AttachmentEntity>

    @Query("UPDATE messages SET delivery=:state WHERE peer_key=:peerKey AND id=:id")
    fun updateDelivery(peerKey: String, id: Long, state: Int)

    @Query("UPDATE messages SET transfer=:state WHERE peer_key=:peerKey AND id=:id")
    fun updateTransfer(peerKey: String, id: Long, state: Int)

    @Query(
        "SELECT message_id FROM attachments WHERE message_peer=:peerKey " +
            "AND transfer_id=:transferId AND transfer_id <> 0 ORDER BY rowid DESC LIMIT 1",
    )
    fun messageIdForTransfer(peerKey: String, transferId: Int): Long?

    @Query("UPDATE messages SET seen=1 WHERE peer_key=:peerKey AND direction=0")
    fun markMessagesSeen(peerKey: String)

    @Query("UPDATE conversations SET unread_count=0 WHERE peer_key=:peerKey")
    fun clearUnread(peerKey: String)
}