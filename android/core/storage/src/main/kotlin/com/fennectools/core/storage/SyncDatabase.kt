package com.fennectools.core.storage

import android.content.Context
import androidx.room.Database
import androidx.room.Room
import androidx.room.RoomDatabase

/** 文件夹自动同步 Room 数据库（独立于 messages.db；schema v1）。 */
@Database(
    entities = [
        SyncProfileEntity::class,
        SyncEntryEntity::class,
        SyncConflictEntity::class,
        SyncRunEntity::class,
    ],
    version = 1,
    exportSchema = true,
)
abstract class SyncDatabase : RoomDatabase() {
    abstract fun syncDao(): SyncDao

    companion object {
        const val NAME = "sync.db"

        fun create(context: Context, name: String = NAME): SyncDatabase =
            Room.databaseBuilder(context.applicationContext, SyncDatabase::class.java, name)
                .build()
    }
}
