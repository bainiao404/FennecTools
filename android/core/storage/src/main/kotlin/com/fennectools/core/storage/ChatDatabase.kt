package com.fennectools.core.storage

import android.content.Context
import androidx.room.Database
import androidx.room.Room
import androidx.room.RoomDatabase

/** 消息中心 Room 数据库（schema v1；后续版本通过 Migration 递增）。 */
@Database(
    entities = [ConversationEntity::class, MessageEntity::class, AttachmentEntity::class],
    version = 1,
    exportSchema = true,
)
abstract class ChatDatabase : RoomDatabase() {
    abstract fun chatDao(): ChatDao

    companion object {
        const val NAME = "messages.db"

        fun create(context: Context, name: String = NAME): ChatDatabase =
            Room.databaseBuilder(context.applicationContext, ChatDatabase::class.java, name)
                .build()
    }
}