//! SQLite-backed clip store.
//!
//! Ported from `core/src/clip_repository.cpp`. The schema, indexes, triggers
//! and the `Main` / `Data` / `Types` / `CopyBuffers` / `MainDeletes` layout are
//! identical to the legacy database so `Ditto.db` data migrated to `RDitto.db`
//! opens and upgrades in place.

use std::time::{Duration, SystemTime, UNIX_EPOCH};

use rusqlite::{params, Connection, OptionalExtension, Row};
use serde::{Deserialize, Serialize};

use crate::clip::{Clip, ClipFormat};
use crate::clip_format::{content_preview, crc32_of, format_map_to_content, FormatMap};
use crate::error::{RDittoError, Result};
use crate::search::{filter_clips, SearchOptions};

const SELECT_COLUMNS: &str = "lID, lDate, mText, lShortCut, lDontAutoDelete, CRC, bIsGroup, \
     lParentID, QuickPasteText, clipOrder, clipGroupOrder, globalShortCut, lastPasteDate, \
     stickyClipOrder, stickyClipGroupOrder, MoveToGroupShortCut, GlobalMoveToGroupShortCut";

const ORDER_BY: &str = "ORDER BY \
     (CASE WHEN lParentID = 0 OR lParentID IS NULL THEN stickyClipOrder ELSE stickyClipGroupOrder END) DESC, \
     (CASE WHEN lParentID = 0 OR lParentID IS NULL THEN clipOrder ELSE clipGroupOrder END) DESC, \
     lID DESC";

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct ClipFilter {
    /// -1: all clips, 0: top level only, >0: children of that group.
    pub parent_id: i64,
    /// Include group rows (`bIsGroup = 1`).
    pub include_groups: bool,
    /// 0 means no limit.
    pub limit: u32,
}

impl Default for ClipFilter {
    fn default() -> Self {
        Self {
            parent_id: -1,
            include_groups: false,
            limit: 0,
        }
    }
}

#[derive(Debug, Clone, Copy, Default, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct RepositoryStats {
    pub clip_count: i64,
    pub group_count: i64,
    pub copy_buffer_entry_count: i64,
    pub format_bytes: i64,
    pub oldest_date: i64,
    pub newest_date: i64,
}

pub struct ClipRepository {
    conn: Connection,
    path: String,
}

fn now_ms() -> i64 {
    SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .map(|d| d.as_millis() as i64)
        .unwrap_or(0)
}

impl ClipRepository {
    pub fn open(path: impl AsRef<std::path::Path>) -> Result<Self> {
        let path_string = path.as_ref().to_string_lossy().into_owned();
        let conn = Connection::open(path.as_ref()).map_err(|error| {
            RDittoError::message(format!("Failed to open database '{path_string}': {error}"))
        })?;
        conn.busy_timeout(Duration::from_millis(5000))?;
        conn.execute_batch("PRAGMA foreign_keys = ON")?;
        let repo = Self {
            conn,
            path: path_string,
        };
        repo.ensure_schema()?;
        Ok(repo)
    }

    /// In-memory database, used by tests and headless runs.
    pub fn open_in_memory() -> Result<Self> {
        let conn = Connection::open_in_memory()?;
        conn.busy_timeout(Duration::from_millis(5000))?;
        conn.execute_batch("PRAGMA foreign_keys = ON")?;
        let repo = Self {
            conn,
            path: ":memory:".to_string(),
        };
        repo.ensure_schema()?;
        Ok(repo)
    }

    pub fn path(&self) -> &str {
        &self.path
    }

    pub fn connection(&self) -> &Connection {
        &self.conn
    }

    fn ensure_schema(&self) -> Result<()> {
        self.conn.execute_batch(
            "PRAGMA auto_vacuum = 1;
             PRAGMA journal_mode = WAL;
             PRAGMA synchronous = NORMAL;

             CREATE TABLE IF NOT EXISTS Main(
                lID INTEGER PRIMARY KEY AUTOINCREMENT,
                lDate INTEGER,
                mText TEXT,
                lShortCut INTEGER,
                lDontAutoDelete INTEGER,
                CRC INTEGER,
                bIsGroup INTEGER,
                lParentID INTEGER,
                QuickPasteText TEXT,
                clipOrder REAL,
                clipGroupOrder REAL,
                globalShortCut INTEGER,
                lastPasteDate INTEGER,
                stickyClipOrder REAL,
                stickyClipGroupOrder REAL,
                MoveToGroupShortCut INTEGER,
                GlobalMoveToGroupShortCut INTEGER);

             CREATE TABLE IF NOT EXISTS Data(
                lID INTEGER PRIMARY KEY AUTOINCREMENT,
                lParentID INTEGER,
                strClipBoardFormat TEXT,
                ooData BLOB);

             CREATE TABLE IF NOT EXISTS Types(
                lID INTEGER PRIMARY KEY AUTOINCREMENT,
                TypeText TEXT);

             CREATE TABLE IF NOT EXISTS CopyBuffers(
                lID INTEGER PRIMARY KEY AUTOINCREMENT,
                lClipID INTEGER,
                lCopyBuffer INTEGER);

             CREATE TABLE IF NOT EXISTS MainDeletes(
                clipID INTEGER,
                modifiedDate);

             CREATE UNIQUE INDEX IF NOT EXISTS Main_ID on Main(lID ASC);
             CREATE UNIQUE INDEX IF NOT EXISTS Data_ID on Data(lID ASC);
             CREATE INDEX IF NOT EXISTS Main_ClipOrder on Main(clipOrder DESC);
             CREATE INDEX IF NOT EXISTS Main_ClipGroupOrder on Main(clipGroupOrder DESC);
             CREATE INDEX IF NOT EXISTS Main_ParentId on Main(lParentID DESC);
             CREATE INDEX IF NOT EXISTS Main_IsGroup on Main(bIsGroup DESC);
             CREATE INDEX IF NOT EXISTS Main_ShortCut on Main(lShortCut DESC);
             CREATE INDEX IF NOT EXISTS Data_ParentId_Format ON Data(lParentID COLLATE BINARY ASC, strClipBoardFormat COLLATE NOCASE ASC);
             CREATE INDEX IF NOT EXISTS Main_TopLevelParentID ON Main(lParentId ASC, stickyClipOrder DESC, bIsGroup ASC, clipOrder DESC);
             CREATE INDEX IF NOT EXISTS Main_TopLevel ON Main(stickyClipOrder DESC, bIsGroup ASC, clipOrder DESC);
             CREATE INDEX IF NOT EXISTS Main_InGroup2 ON Main(lParentId ASC, stickyClipGroupOrder DESC, bIsGroup ASC, clipGroupOrder DESC);
             CREATE INDEX IF NOT EXISTS Main_ShortCut2 on Main(lShortCut DESC, globalShortCut DESC);
             CREATE INDEX IF NOT EXISTS Main_MoveToGroup on Main(MoveToGroupShortCut DESC, GlobalMoveToGroupShortCut DESC);
             CREATE INDEX IF NOT EXISTS Main_CRC on Main(CRC ASC);

             CREATE TRIGGER IF NOT EXISTS delete_data_trigger BEFORE DELETE ON Main FOR EACH ROW
             BEGIN INSERT INTO MainDeletes VALUES(old.lID, datetime('now')); END;

             CREATE TRIGGER IF NOT EXISTS MainDeletes_delete_data_trigger BEFORE DELETE ON MainDeletes
             FOR EACH ROW BEGIN
                DELETE FROM CopyBuffers WHERE lClipID = old.clipID;
                DELETE FROM Data WHERE lParentID = old.clipID;
             END;",
        )?;
        Ok(())
    }

    fn with_transaction<T>(&self, body: impl FnOnce() -> Result<T>) -> Result<T> {
        self.conn.execute_batch("BEGIN")?;
        match body() {
            Ok(value) => {
                self.conn.execute_batch("COMMIT")?;
                Ok(value)
            }
            Err(error) => {
                let _ = self.conn.execute_batch("ROLLBACK");
                Err(error)
            }
        }
    }

    fn row_to_clip(row: &Row<'_>) -> rusqlite::Result<Clip> {
        Ok(Clip {
            id: row.get::<_, Option<i64>>(0)?.unwrap_or(0),
            date: row.get::<_, Option<i64>>(1)?.unwrap_or(0),
            text: row.get::<_, Option<String>>(2)?.unwrap_or_default(),
            shortcut: row.get::<_, Option<i64>>(3)?.unwrap_or(0),
            dont_auto_delete: row.get::<_, Option<i64>>(4)?.unwrap_or(0) != 0,
            crc: row.get::<_, Option<i64>>(5)?.unwrap_or(0) as u32,
            is_group: row.get::<_, Option<i64>>(6)?.unwrap_or(0) != 0,
            parent_id: row.get::<_, Option<i64>>(7)?.unwrap_or(0),
            quick_paste_text: row.get::<_, Option<String>>(8)?.unwrap_or_default(),
            clip_order: row.get::<_, Option<f64>>(9)?.unwrap_or(0.0),
            clip_group_order: row.get::<_, Option<f64>>(10)?.unwrap_or(0.0),
            global_shortcut: row.get::<_, Option<i64>>(11)?.unwrap_or(0),
            last_paste_date: row.get::<_, Option<i64>>(12)?.unwrap_or(0),
            sticky_clip_order: row.get::<_, Option<f64>>(13)?.unwrap_or(0.0),
            sticky_clip_group_order: row.get::<_, Option<f64>>(14)?.unwrap_or(0.0),
            move_to_group_shortcut: row.get::<_, Option<i64>>(15)?.unwrap_or(0),
            global_move_to_group_shortcut: row.get::<_, Option<i64>>(16)?.unwrap_or(0),
            formats: Vec::new(),
        })
    }

    fn load_formats(&self, clip: &mut Clip) -> Result<()> {
        let mut stmt = self.conn.prepare(
            "SELECT strClipBoardFormat, ooData FROM Data WHERE lParentID = ? ORDER BY lID ASC",
        )?;
        let rows = stmt.query_map(params![clip.id], |row| {
            Ok(ClipFormat {
                name: row.get::<_, Option<String>>(0)?.unwrap_or_default(),
                data: row.get::<_, Option<Vec<u8>>>(1)?.unwrap_or_default(),
            })
        })?;
        for format in rows {
            clip.formats.push(format?);
        }
        Ok(())
    }

    fn finish_clip(&self, mut clip: Clip) -> Result<Clip> {
        self.load_formats(&mut clip)?;
        if clip.text.is_empty() && !clip.is_group {
            clip.text = content_preview(&format_map_to_content(&clip.format_map()));
        }
        if clip.quick_paste_text.is_empty() {
            clip.quick_paste_text = clip.text.clone();
        }
        Ok(clip)
    }

    fn query_clips(&self, where_clause: &str, limit: u32) -> Result<Vec<Clip>> {
        let mut sql = format!("SELECT {SELECT_COLUMNS} FROM Main ");
        if !where_clause.is_empty() {
            sql.push_str("WHERE ");
            sql.push_str(where_clause);
            sql.push(' ');
        }
        sql.push_str(ORDER_BY);
        if limit > 0 {
            sql.push_str(&format!(" LIMIT {limit}"));
        }

        let mut stmt = self.conn.prepare(&sql)?;
        let rows = stmt.query_map([], Self::row_to_clip)?;
        let mut raw = Vec::new();
        for row in rows {
            raw.push(row?);
        }
        let mut clips = Vec::with_capacity(raw.len());
        for clip in raw {
            clips.push(self.finish_clip(clip)?);
        }
        Ok(clips)
    }

    pub fn clips(&self, filter: &ClipFilter) -> Result<Vec<Clip>> {
        let mut conditions = Vec::new();
        if filter.parent_id >= 0 {
            conditions.push(format!("lParentID = {}", filter.parent_id));
        }
        if !filter.include_groups {
            conditions.push("bIsGroup = 0".to_string());
        }
        self.query_clips(&conditions.join(" AND "), filter.limit)
    }

    pub fn search(&self, options: &SearchOptions, filter: &ClipFilter) -> Result<Vec<Clip>> {
        filter_clips(&self.clips(filter)?, options)
    }

    pub fn clip_by_id(&self, id: i64) -> Result<Option<Clip>> {
        let mut stmt = self
            .conn
            .prepare(&format!("SELECT {SELECT_COLUMNS} FROM Main WHERE lID = ?"))?;
        let clip = stmt.query_row(params![id], Self::row_to_clip).optional()?;
        match clip {
            Some(clip) => Ok(Some(self.finish_clip(clip)?)),
            None => Ok(None),
        }
    }

    fn insert_clip_row(&self, clip: &Clip) -> Result<i64> {
        self.conn.execute(
            "INSERT INTO Main(lDate, mText, lShortCut, lDontAutoDelete, CRC, bIsGroup, lParentID, \
             QuickPasteText, clipOrder, clipGroupOrder, globalShortCut, lastPasteDate, \
             stickyClipOrder, stickyClipGroupOrder, MoveToGroupShortCut, GlobalMoveToGroupShortCut) \
             VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)",
            params![
                clip.date,
                clip.text,
                clip.shortcut,
                if clip.dont_auto_delete { 1 } else { 0 },
                clip.crc as i64,
                if clip.is_group { 1 } else { 0 },
                clip.parent_id,
                clip.quick_paste_text,
                clip.clip_order,
                clip.clip_group_order,
                clip.global_shortcut,
                clip.last_paste_date,
                clip.sticky_clip_order,
                clip.sticky_clip_group_order,
                clip.move_to_group_shortcut,
                clip.global_move_to_group_shortcut,
            ],
        )?;
        Ok(self.conn.last_insert_rowid())
    }

    fn insert_formats(&self, clip_id: i64, formats: &[ClipFormat]) -> Result<()> {
        let mut stmt = self
            .conn
            .prepare("INSERT INTO Data(lParentID, strClipBoardFormat, ooData) VALUES(?, ?, ?)")?;
        for format in formats {
            stmt.execute(params![clip_id, format.name, format.data])?;
        }
        Ok(())
    }

    /// Returns the new id, or the id of the existing identical clip when
    /// `dedupe` is enabled and a matching clip is already stored.
    pub fn add_clip(&self, input: &Clip, dedupe: bool) -> Result<i64> {
        let mut clip = input.clone();
        if clip.date == 0 {
            clip.date = now_ms();
        }
        if clip.clip_order == 0.0 {
            clip.clip_order = clip.date as f64;
        }
        if clip.parent_id != 0 && clip.clip_group_order == 0.0 {
            clip.clip_group_order = clip.date as f64;
        }
        if clip.crc == 0 {
            clip.crc = compute_crc(&clip);
        }
        if clip.quick_paste_text.is_empty() {
            clip.quick_paste_text = clip.text.clone();
        }

        if dedupe && !clip.is_group {
            let mut stmt = self.conn.prepare(&format!(
                "SELECT {SELECT_COLUMNS} FROM Main WHERE bIsGroup = 0 AND CRC = ? ORDER BY lID DESC"
            ))?;
            let rows = stmt.query_map(params![clip.crc as i64], Self::row_to_clip)?;
            let mut existing_rows = Vec::new();
            for row in rows {
                existing_rows.push(row?);
            }
            drop(stmt);

            for mut existing in existing_rows {
                self.load_formats(&mut existing)?;
                if existing.parent_id == clip.parent_id
                    && same_formats(&existing.formats, &clip.formats)
                {
                    self.conn.execute(
                        "UPDATE Main SET lDate = ?, clipOrder = ?, clipGroupOrder = ? WHERE lID = ?",
                        params![
                            clip.date,
                            clip.date as f64,
                            clip.date as f64,
                            existing.id
                        ],
                    )?;
                    return Ok(existing.id);
                }
            }
        }

        self.with_transaction(|| {
            let id = self.insert_clip_row(&clip)?;
            self.insert_formats(id, &clip.formats)?;
            Ok(id)
        })
    }

    pub fn add_content(&self, formats: &FormatMap, parent_id: i64, dedupe: bool) -> Result<i64> {
        let content = format_map_to_content(formats);
        let mut clip = Clip {
            text: content_preview(&content),
            parent_id,
            date: now_ms(),
            ..Clip::default()
        };
        clip.quick_paste_text = clip.text.clone();
        clip.clip_order = clip.date as f64;
        clip.clip_group_order = clip.date as f64;
        clip.formats = formats
            .iter()
            .map(|(name, data)| ClipFormat {
                name: name.clone(),
                data: data.clone(),
            })
            .collect();
        clip.crc = compute_crc(&clip);
        self.add_clip(&clip, dedupe)
    }

    /// Clips newer than `since` (epoch ms), oldest first. Groups are skipped:
    /// LAN sync only carries the clipboard history, not local organisation.
    pub fn sync_page(&self, since: i64, offset: u32, limit: u32) -> Result<Vec<Clip>> {
        let mut stmt = self.conn.prepare(&format!(
            "SELECT {SELECT_COLUMNS} FROM Main WHERE bIsGroup = 0 AND lDate > ? \
             ORDER BY lDate ASC, lID ASC LIMIT ? OFFSET ?"
        ))?;
        let rows = stmt.query_map(
            params![since, limit.max(1) as i64, offset as i64],
            Self::row_to_clip,
        )?;
        let mut raw = Vec::new();
        for row in rows {
            raw.push(row?);
        }
        drop(stmt);

        let mut clips = Vec::with_capacity(raw.len());
        for clip in raw {
            clips.push(self.finish_clip(clip)?);
        }
        Ok(clips)
    }

    /// Number of clips `sync_page` would return for `since`.
    pub fn sync_count(&self, since: i64) -> Result<i64> {
        Ok(self.conn.query_row(
            "SELECT COUNT(*) FROM Main WHERE bIsGroup = 0 AND lDate > ?",
            params![since],
            |row| row.get(0),
        )?)
    }

    /// Inserts a clip received from another device, keeping its original date.
    /// Returns `None` when an identical clip (same CRC and same formats) is
    /// already stored, so pulling the same history twice adds nothing.
    pub fn import_clip(&self, input: &Clip) -> Result<Option<i64>> {
        if input.is_group {
            return Ok(None);
        }
        let mut clip = input.clone();
        if clip.date == 0 {
            clip.date = now_ms();
        }
        clip.clip_order = clip.date as f64;
        clip.clip_group_order = 0.0;
        clip.parent_id = 0;
        if clip.crc == 0 {
            clip.crc = compute_crc(&clip);
        }
        if clip.text.is_empty() {
            clip.text = content_preview(&format_map_to_content(&clip.format_map()));
        }
        if clip.quick_paste_text.is_empty() {
            clip.quick_paste_text = clip.text.clone();
        }

        let mut stmt = self.conn.prepare(&format!(
            "SELECT {SELECT_COLUMNS} FROM Main WHERE bIsGroup = 0 AND CRC = ?"
        ))?;
        let rows = stmt.query_map(params![clip.crc as i64], Self::row_to_clip)?;
        let mut existing_rows = Vec::new();
        for row in rows {
            existing_rows.push(row?);
        }
        drop(stmt);
        for mut existing in existing_rows {
            self.load_formats(&mut existing)?;
            if same_formats(&existing.formats, &clip.formats) {
                return Ok(None);
            }
        }

        let id = self.with_transaction(|| {
            let id = self.insert_clip_row(&clip)?;
            self.insert_formats(id, &clip.formats)?;
            Ok(id)
        })?;
        Ok(Some(id))
    }

    pub fn update_clip(&self, clip: &Clip) -> Result<bool> {
        if clip.id <= 0 {
            return Ok(false);
        }
        self.with_transaction(|| {
            let changed = self.conn.execute(
                "UPDATE Main SET lDate = ?, mText = ?, lShortCut = ?, lDontAutoDelete = ?, CRC = ?, \
                 bIsGroup = ?, lParentID = ?, QuickPasteText = ?, clipOrder = ?, clipGroupOrder = ?, \
                 globalShortCut = ?, lastPasteDate = ?, stickyClipOrder = ?, stickyClipGroupOrder = ?, \
                 MoveToGroupShortCut = ?, GlobalMoveToGroupShortCut = ? WHERE lID = ?",
                params![
                    clip.date,
                    clip.text,
                    clip.shortcut,
                    if clip.dont_auto_delete { 1 } else { 0 },
                    clip.crc as i64,
                    if clip.is_group { 1 } else { 0 },
                    clip.parent_id,
                    clip.quick_paste_text,
                    clip.clip_order,
                    clip.clip_group_order,
                    clip.global_shortcut,
                    clip.last_paste_date,
                    clip.sticky_clip_order,
                    clip.sticky_clip_group_order,
                    clip.move_to_group_shortcut,
                    clip.global_move_to_group_shortcut,
                    clip.id,
                ],
            )? > 0;
            if !clip.formats.is_empty() {
                self.conn
                    .execute("DELETE FROM Data WHERE lParentID = ?", params![clip.id])?;
                self.insert_formats(clip.id, &clip.formats)?;
            }
            Ok(changed)
        })
    }

    pub fn delete_clip(&self, id: i64) -> Result<bool> {
        self.delete_clip_with_data(id)
    }

    pub fn delete_clip_with_data(&self, id: i64) -> Result<bool> {
        self.with_transaction(|| {
            let removed = self
                .conn
                .execute("DELETE FROM Main WHERE lID = ?", params![id])?
                > 0;
            // Fire the legacy cleanup trigger, then make sure dependent rows are
            // gone even on databases created without triggers.
            self.conn
                .execute("DELETE FROM MainDeletes WHERE clipID = ?", params![id])?;
            self.conn
                .execute("DELETE FROM Data WHERE lParentID = ?", params![id])?;
            self.conn
                .execute("DELETE FROM CopyBuffers WHERE lClipID = ?", params![id])?;
            Ok(removed)
        })
    }

    pub fn delete_all_clips(&self) -> Result<i64> {
        let all = self.clips(&ClipFilter {
            parent_id: -1,
            include_groups: true,
            limit: 0,
        })?;
        let mut removed = 0i64;
        for clip in all {
            if self.delete_clip_with_data(clip.id)? {
                removed += 1;
            }
        }
        Ok(removed)
    }

    pub fn delete_by_age(&self, older_than_epoch_ms: i64, skip_pinned: bool) -> Result<i64> {
        let all = self.clips(&ClipFilter::default())?;
        let mut removed = 0i64;
        for clip in all {
            if clip.date >= older_than_epoch_ms {
                continue;
            }
            if skip_pinned && (clip.pinned() || clip.dont_auto_delete) {
                continue;
            }
            if self.delete_clip_with_data(clip.id)? {
                removed += 1;
            }
        }
        Ok(removed)
    }

    /// Deletes oldest non-pinned clips until the clip count and total format
    /// storage are within the configured limits (0 = unlimited).
    pub fn prune(&self, max_clips: i64, max_total_bytes: i64) -> Result<i64> {
        if max_clips <= 0 && max_total_bytes <= 0 {
            return Ok(0);
        }
        let mut removed = 0i64;
        loop {
            let mut need_prune = false;
            if max_clips > 0 && self.count_clips(false)? > max_clips {
                need_prune = true;
            }
            if max_total_bytes > 0 && self.total_data_bytes()? > max_total_bytes {
                need_prune = true;
            }
            if !need_prune {
                break;
            }
            let all = self.clips(&ClipFilter::default())?;
            let mut deleted = false;
            for clip in all.iter().rev() {
                if clip.pinned() || clip.dont_auto_delete {
                    continue;
                }
                if self.delete_clip_with_data(clip.id)? {
                    removed += 1;
                    deleted = true;
                    break;
                }
            }
            if !deleted {
                break;
            }
        }
        Ok(removed)
    }

    pub fn create_group(&self, name: &str, parent_id: i64) -> Result<i64> {
        let group = Clip {
            is_group: true,
            text: name.to_string(),
            quick_paste_text: name.to_string(),
            parent_id,
            date: now_ms(),
            ..Clip::default()
        };
        let group = Clip {
            clip_order: group.date as f64,
            clip_group_order: group.date as f64,
            ..group
        };
        self.with_transaction(|| self.insert_clip_row(&group))
    }

    pub fn rename_group(&self, id: i64, name: &str) -> Result<bool> {
        Ok(self.conn.execute(
            "UPDATE Main SET mText = ?, QuickPasteText = ? WHERE lID = ? AND bIsGroup = 1",
            params![name, name, id],
        )? > 0)
    }

    pub fn move_clip_to_group(&self, clip_id: i64, group_id: i64) -> Result<bool> {
        let order = now_ms() as f64;
        Ok(self.conn.execute(
            "UPDATE Main SET lParentID = ?, clipGroupOrder = CASE WHEN ? = 0 THEN clipOrder ELSE ? END \
             WHERE lID = ?",
            params![group_id, group_id, order, clip_id],
        )? > 0)
    }

    pub fn set_pinned(&self, clip_id: i64, pinned: bool) -> Result<bool> {
        let Some(clip) = self.clip_by_id(clip_id)? else {
            return Ok(false);
        };
        let value = if pinned { 1.0 } else { 0.0 };
        Ok(self.conn.execute(
            "UPDATE Main SET stickyClipOrder = ?, stickyClipGroupOrder = ? WHERE lID = ?",
            params![
                if clip.parent_id == 0 { value } else { 0.0 },
                if clip.parent_id == 0 { 0.0 } else { value },
                clip_id
            ],
        )? > 0)
    }

    pub fn touch_clip(&self, clip_id: i64) -> Result<bool> {
        let now = now_ms();
        Ok(self.conn.execute(
            "UPDATE Main SET lDate = ?, \
             clipOrder = CASE WHEN lParentID = 0 OR lParentID IS NULL THEN ? ELSE clipOrder END, \
             clipGroupOrder = CASE WHEN lParentID = 0 OR lParentID IS NULL THEN clipGroupOrder ELSE ? END \
             WHERE lID = ?",
            params![now, now as f64, now as f64, clip_id],
        )? > 0)
    }

    pub fn mark_pasted(&self, clip_id: i64) -> Result<bool> {
        Ok(self.conn.execute(
            "UPDATE Main SET lastPasteDate = ? WHERE lID = ?",
            params![now_ms(), clip_id],
        )? > 0)
    }

    pub fn assign_copy_buffer(&self, buffer: i32, clip_id: i64) -> Result<bool> {
        let exists: Option<i64> = self
            .conn
            .query_row(
                "SELECT 1 FROM CopyBuffers WHERE lCopyBuffer = ? AND lClipID = ?",
                params![buffer, clip_id],
                |row| row.get(0),
            )
            .optional()?;
        if exists.is_some() {
            return Ok(true);
        }
        self.conn.execute(
            "INSERT INTO CopyBuffers(lClipID, lCopyBuffer) VALUES(?, ?)",
            params![clip_id, buffer],
        )?;
        Ok(true)
    }

    pub fn remove_from_copy_buffer(&self, buffer: i32, clip_id: i64) -> Result<bool> {
        Ok(self.conn.execute(
            "DELETE FROM CopyBuffers WHERE lCopyBuffer = ? AND lClipID = ?",
            params![buffer, clip_id],
        )? > 0)
    }

    pub fn clips_in_copy_buffer(&self, buffer: i32) -> Result<Vec<Clip>> {
        let mut stmt = self
            .conn
            .prepare("SELECT lClipID FROM CopyBuffers WHERE lCopyBuffer = ? ORDER BY lID ASC")?;
        let ids: Vec<i64> = stmt
            .query_map(params![buffer], |row| row.get::<_, i64>(0))?
            .collect::<rusqlite::Result<_>>()?;
        drop(stmt);

        let mut result = Vec::new();
        for id in ids {
            if let Some(clip) = self.clip_by_id(id)? {
                result.push(clip);
            }
        }
        Ok(result)
    }

    pub fn copy_buffer_of(&self, clip_id: i64) -> Result<Vec<i32>> {
        let mut stmt = self.conn.prepare(
            "SELECT lCopyBuffer FROM CopyBuffers WHERE lClipID = ? ORDER BY lCopyBuffer ASC",
        )?;
        let rows = stmt.query_map(params![clip_id], |row| row.get::<_, i32>(0))?;
        let mut result = Vec::new();
        for row in rows {
            result.push(row?);
        }
        Ok(result)
    }

    pub fn count_clips(&self, include_groups: bool) -> Result<i64> {
        let sql = if include_groups {
            "SELECT COUNT(*) FROM Main"
        } else {
            "SELECT COUNT(*) FROM Main WHERE bIsGroup = 0"
        };
        Ok(self.conn.query_row(sql, [], |row| row.get(0))?)
    }

    pub fn count_all_rows(&self) -> Result<i64> {
        Ok(self
            .conn
            .query_row("SELECT COUNT(*) FROM Main", [], |row| row.get(0))?)
    }

    pub fn total_data_bytes(&self) -> Result<i64> {
        Ok(self.conn.query_row(
            "SELECT COALESCE(SUM(length(ooData)), 0) FROM Data",
            [],
            |row| row.get(0),
        )?)
    }

    pub fn stats(&self) -> Result<RepositoryStats> {
        let mut stats = RepositoryStats::default();
        self.conn.query_row(
            "SELECT \
             SUM(CASE WHEN bIsGroup = 0 THEN 1 ELSE 0 END), \
             SUM(CASE WHEN bIsGroup = 1 THEN 1 ELSE 0 END), \
             MIN(CASE WHEN bIsGroup = 0 THEN lDate ELSE NULL END), \
             MAX(CASE WHEN bIsGroup = 0 THEN lDate ELSE NULL END) \
             FROM Main",
            [],
            |row| {
                stats.clip_count = row.get::<_, Option<i64>>(0)?.unwrap_or(0);
                stats.group_count = row.get::<_, Option<i64>>(1)?.unwrap_or(0);
                stats.oldest_date = row.get::<_, Option<i64>>(2)?.unwrap_or(0);
                stats.newest_date = row.get::<_, Option<i64>>(3)?.unwrap_or(0);
                Ok(())
            },
        )?;
        stats.copy_buffer_entry_count =
            self.conn
                .query_row("SELECT COUNT(*) FROM CopyBuffers", [], |row| row.get(0))?;
        stats.format_bytes = self.total_data_bytes()?;
        Ok(stats)
    }

    pub fn export_xml(&self) -> Result<String> {
        let all = self.clips(&ClipFilter {
            parent_id: -1,
            include_groups: true,
            limit: 0,
        })?;
        let mut xml = String::from(
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<RDittoExport version=\"1\">\n",
        );
        for clip in all {
            xml.push_str(&format!(
                "  <Clip id=\"{}\" date=\"{}\" parentId=\"{}\" isGroup=\"{}\" pinned=\"{}\" \
                 dontAutoDelete=\"{}\" shortcut=\"{}\" globalShortcut=\"{}\" crc=\"{}\" text=\"{}\" \
                 quickPasteText=\"{}\">\n",
                clip.id,
                clip.date,
                clip.parent_id,
                if clip.is_group { 1 } else { 0 },
                if clip.pinned() { 1 } else { 0 },
                if clip.dont_auto_delete { 1 } else { 0 },
                clip.shortcut,
                clip.global_shortcut,
                clip.crc,
                xml_escape(&clip.text),
                xml_escape(&clip.quick_paste_text),
            ));
            for format in &clip.formats {
                xml.push_str(&format!(
                    "    <Format name=\"{}\">{}</Format>\n",
                    xml_escape(&format.name),
                    base64_encode(&format.data)
                ));
            }
            xml.push_str("  </Clip>\n");
        }
        xml.push_str("</RDittoExport>\n");
        Ok(xml)
    }

    pub fn import_xml(&self, xml: &str) -> Result<i64> {
        let mut imported = 0i64;
        let mut pos = 0usize;
        while let Some(start) = xml[pos..].find("<Clip ").map(|i| pos + i) {
            let Some(open_end) = xml[start..].find('>').map(|i| start + i) else {
                break;
            };
            let Some(close) = xml[open_end..].find("</Clip>").map(|i| open_end + i) else {
                break;
            };
            let attrs = &xml[start + 6..open_end];
            let body = &xml[open_end + 1..close];

            let date = attr_value(attrs, "date").parse::<i64>().unwrap_or(0);
            let parent_id = attr_value(attrs, "parentId").parse::<i64>().unwrap_or(0);
            let is_group = attr_value(attrs, "isGroup") == "1";
            let pinned = attr_value(attrs, "pinned") == "1";
            let mut clip = Clip {
                date,
                parent_id,
                is_group,
                dont_auto_delete: attr_value(attrs, "dontAutoDelete") == "1",
                shortcut: attr_value(attrs, "shortcut").parse::<i64>().unwrap_or(0),
                global_shortcut: attr_value(attrs, "globalShortcut")
                    .parse::<i64>()
                    .unwrap_or(0),
                text: attr_value(attrs, "text"),
                quick_paste_text: attr_value(attrs, "quickPasteText"),
                clip_order: date as f64,
                clip_group_order: date as f64,
                ..Clip::default()
            };
            if pinned {
                if clip.parent_id == 0 {
                    clip.sticky_clip_order = 1.0;
                } else {
                    clip.sticky_clip_group_order = 1.0;
                }
            }

            let mut fmt_pos = 0usize;
            while let Some(fs) = body[fmt_pos..].find("<Format name=\"").map(|i| fmt_pos + i) {
                let name_start = fs + 14;
                let Some(name_end) = body[name_start..].find('"').map(|i| name_start + i) else {
                    break;
                };
                let Some(tag_end) = body[name_end..].find('>').map(|i| name_end + i) else {
                    break;
                };
                let Some(fmt_close) = body[tag_end..].find("</Format>").map(|i| tag_end + i) else {
                    break;
                };
                clip.formats.push(ClipFormat {
                    name: xml_unescape(&body[name_start..name_end]),
                    data: base64_decode(&body[tag_end + 1..fmt_close]),
                });
                fmt_pos = fmt_close + 9;
            }

            if clip.is_group {
                self.create_group(&clip.text, clip.parent_id)?;
            } else {
                if clip.text.is_empty() && !clip.formats.is_empty() {
                    clip.text = content_preview(&format_map_to_content(&clip.format_map()));
                }
                self.add_clip(&clip, false)?;
            }
            imported += 1;
            pos = close + 7;
        }
        Ok(imported)
    }
}

fn compute_crc(clip: &Clip) -> u32 {
    let content = format_map_to_content(&clip.format_map());
    let seed = if clip.text.is_empty() {
        content_preview(&content)
    } else {
        clip.text.clone()
    };
    let mut payload = seed.into_bytes();
    let mut formats = clip.formats.clone();
    formats.sort_by(|a, b| a.name.cmp(&b.name));
    for format in &formats {
        payload.push(0x1f);
        payload.extend_from_slice(format.name.as_bytes());
        payload.push(0x1f);
        payload.extend_from_slice(&format.data);
    }
    crc32_of(&payload)
}

fn same_formats(a: &[ClipFormat], b: &[ClipFormat]) -> bool {
    let mut left = a.to_vec();
    let mut right = b.to_vec();
    left.sort_by(|x, y| x.name.cmp(&y.name));
    right.sort_by(|x, y| x.name.cmp(&y.name));
    left == right
}

fn xml_escape(value: &str) -> String {
    let mut out = String::with_capacity(value.len());
    for ch in value.chars() {
        match ch {
            '&' => out.push_str("&amp;"),
            '<' => out.push_str("&lt;"),
            '>' => out.push_str("&gt;"),
            '"' => out.push_str("&quot;"),
            '\'' => out.push_str("&apos;"),
            _ => out.push(ch),
        }
    }
    out
}

fn xml_unescape(value: &str) -> String {
    let mut out = String::with_capacity(value.len());
    let mut chars = value.char_indices().peekable();
    while let Some((index, ch)) = chars.next() {
        if ch == '&' {
            if let Some(semi) = value[index..].find(';').map(|i| index + i) {
                match &value[index + 1..semi] {
                    "amp" => {
                        out.push('&');
                        while let Some((i, _)) = chars.peek() {
                            if *i < semi + 1 {
                                chars.next();
                            } else {
                                break;
                            }
                        }
                        continue;
                    }
                    "lt" => {
                        out.push('<');
                        while let Some((i, _)) = chars.peek() {
                            if *i < semi + 1 {
                                chars.next();
                            } else {
                                break;
                            }
                        }
                        continue;
                    }
                    "gt" => {
                        out.push('>');
                        while let Some((i, _)) = chars.peek() {
                            if *i < semi + 1 {
                                chars.next();
                            } else {
                                break;
                            }
                        }
                        continue;
                    }
                    "quot" => {
                        out.push('"');
                        while let Some((i, _)) = chars.peek() {
                            if *i < semi + 1 {
                                chars.next();
                            } else {
                                break;
                            }
                        }
                        continue;
                    }
                    "apos" => {
                        out.push('\'');
                        while let Some((i, _)) = chars.peek() {
                            if *i < semi + 1 {
                                chars.next();
                            } else {
                                break;
                            }
                        }
                        continue;
                    }
                    _ => {}
                }
            }
        }
        out.push(ch);
    }
    out
}

fn attr_value(attributes: &str, name: &str) -> String {
    let needle = format!("{name}=\"");
    let Some(pos) = attributes.find(&needle) else {
        return String::new();
    };
    let value_start = pos + needle.len();
    let Some(end) = attributes[value_start..].find('"').map(|i| value_start + i) else {
        return String::new();
    };
    xml_unescape(&attributes[value_start..end])
}

fn base64_encode(data: &[u8]) -> String {
    const ALPHABET: &[u8; 64] = b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    let mut out = String::with_capacity(data.len().div_ceil(3) * 4);
    let mut i = 0usize;
    while i + 2 < data.len() {
        let triple = ((data[i] as u32) << 16) | ((data[i + 1] as u32) << 8) | data[i + 2] as u32;
        out.push(ALPHABET[((triple >> 18) & 0x3F) as usize] as char);
        out.push(ALPHABET[((triple >> 12) & 0x3F) as usize] as char);
        out.push(ALPHABET[((triple >> 6) & 0x3F) as usize] as char);
        out.push(ALPHABET[(triple & 0x3F) as usize] as char);
        i += 3;
    }
    if i < data.len() {
        let mut triple = (data[i] as u32) << 16;
        if i + 1 < data.len() {
            triple |= (data[i + 1] as u32) << 8;
        }
        out.push(ALPHABET[((triple >> 18) & 0x3F) as usize] as char);
        out.push(ALPHABET[((triple >> 12) & 0x3F) as usize] as char);
        out.push(if i + 1 < data.len() {
            ALPHABET[((triple >> 6) & 0x3F) as usize] as char
        } else {
            '='
        });
        out.push('=');
    }
    out
}

fn base64_decode(input: &str) -> Vec<u8> {
    fn value(byte: u8) -> Option<u32> {
        match byte {
            b'A'..=b'Z' => Some((byte - b'A') as u32),
            b'a'..=b'z' => Some((byte - b'a' + 26) as u32),
            b'0'..=b'9' => Some((byte - b'0' + 52) as u32),
            b'+' => Some(62),
            b'/' => Some(63),
            _ => None,
        }
    }

    let mut out = Vec::new();
    let mut buffer: u32 = 0;
    let mut bits = 0i32;
    for byte in input.bytes() {
        if matches!(byte, b'=' | b'\r' | b'\n' | b' ' | b'\t') {
            continue;
        }
        let Some(v) = value(byte) else { continue };
        buffer = (buffer << 6) | v;
        bits += 6;
        if bits >= 8 {
            bits -= 8;
            out.push(((buffer >> bits) & 0xFF) as u8);
        }
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::clip_format::{
        content_to_format_map, utf8_to_utf16le, ClipContent, FORMAT_HDROP, FORMAT_UNICODE_TEXT,
    };

    fn text_formats(text: &str) -> FormatMap {
        let content = ClipContent {
            text: text.to_string(),
            ..ClipContent::default()
        };
        content_to_format_map(&content)
    }

    fn temp_db(name: &str) -> (std::path::PathBuf, std::path::PathBuf) {
        let dir = std::env::temp_dir().join(format!(
            "rditto-rs-{name}-{}-{:?}",
            std::process::id(),
            std::time::SystemTime::now()
                .duration_since(std::time::UNIX_EPOCH)
                .unwrap()
                .as_nanos()
        ));
        std::fs::create_dir_all(&dir).unwrap();
        let db = dir.join("RDitto.db");
        (dir, db)
    }

    #[test]
    fn schema_and_legacy_compat() {
        let (dir, path) = temp_db("repo");
        let repo = ClipRepository::open(&path).unwrap();

        let mut stmt = repo
            .connection()
            .prepare("SELECT name FROM sqlite_master WHERE type='table' ORDER BY name")
            .unwrap();
        let names: Vec<String> = stmt
            .query_map([], |row| row.get::<_, String>(0))
            .unwrap()
            .collect::<rusqlite::Result<_>>()
            .unwrap();
        drop(stmt);
        for table in ["Main", "Data", "Types", "CopyBuffers", "MainDeletes"] {
            assert!(names.iter().any(|n| n == table), "missing table {table}");
        }

        repo.connection()
            .execute_batch(
                "INSERT INTO Main(lID, lDate, mText, bIsGroup, lParentID, clipOrder) \
                 VALUES(42, 1700000000000, 'legacy text', 0, 0, 1700000000000)",
            )
            .unwrap();
        repo.connection()
            .execute(
                "INSERT INTO Data(lParentID, strClipBoardFormat, ooData) VALUES(?, ?, ?)",
                params![42i64, FORMAT_UNICODE_TEXT, utf8_to_utf16le("legacy text")],
            )
            .unwrap();

        let legacy = repo.clip_by_id(42).unwrap().unwrap();
        assert_eq!(legacy.text, "legacy text");
        assert_eq!(legacy.date, 1_700_000_000_000);
        assert_eq!(legacy.formats.len(), 1);

        repo.connection()
            .execute_batch(
                "INSERT INTO Main(lID, lDate, mText, bIsGroup, lParentID, clipOrder) \
                 VALUES(100, 1700000000001, 'Legacy Group', 1, 0, 1700000000001);
                 INSERT INTO Main(lID, lDate, mText, bIsGroup, lParentID, clipOrder) \
                 VALUES(43, 1700000000002, 'grouped legacy', 0, 100, 1700000000002);",
            )
            .unwrap();
        repo.connection()
            .execute(
                "INSERT INTO Data(lParentID, strClipBoardFormat, ooData) VALUES(?, ?, ?)",
                params![
                    43i64,
                    FORMAT_UNICODE_TEXT,
                    utf8_to_utf16le("grouped legacy")
                ],
            )
            .unwrap();
        repo.connection()
            .execute_batch("INSERT INTO CopyBuffers(lClipID, lCopyBuffer) VALUES(42, 3)")
            .unwrap();

        let grouped = repo.clip_by_id(43).unwrap().unwrap();
        assert_eq!(grouped.parent_id, 100);
        assert_eq!(grouped.text, "grouped legacy");

        let buffered = repo.clips_in_copy_buffer(3).unwrap();
        assert_eq!(buffered.len(), 1);
        assert_eq!(buffered[0].id, 42);

        assert!(repo.delete_clip_with_data(42).unwrap());
        let data_rows: i64 = repo
            .connection()
            .query_row(
                "SELECT COUNT(*) FROM Data WHERE lParentID = 42",
                [],
                |row| row.get(0),
            )
            .unwrap();
        assert_eq!(data_rows, 0);
        let buffer_rows: i64 = repo
            .connection()
            .query_row(
                "SELECT COUNT(*) FROM CopyBuffers WHERE lClipID = 42",
                [],
                |row| row.get(0),
            )
            .unwrap();
        assert_eq!(buffer_rows, 0);

        let _ = std::fs::remove_dir_all(dir);
    }

    #[test]
    fn add_dedupe_and_pin() {
        let repo = ClipRepository::open_in_memory().unwrap();

        let id1 = repo.add_content(&text_formats("first"), 0, true).unwrap();
        let id2 = repo.add_content(&text_formats("second"), 0, true).unwrap();
        assert!(id1 > 0 && id2 > id1);
        assert_eq!(repo.count_clips(false).unwrap(), 2);

        let dup = repo.add_content(&text_formats("first"), 0, true).unwrap();
        assert_eq!(dup, id1);
        assert_eq!(repo.count_clips(false).unwrap(), 2);

        let no_dedupe = repo.add_content(&text_formats("first"), 0, false).unwrap();
        assert_ne!(no_dedupe, id1);
        assert_eq!(repo.count_clips(false).unwrap(), 3);

        assert!(repo.set_pinned(id1, true).unwrap());
        let clips = repo.clips(&ClipFilter::default()).unwrap();
        assert_eq!(clips[0].id, id1);
        assert!(clips[0].pinned());

        assert!(repo.set_pinned(id1, false).unwrap());
        let clips = repo.clips(&ClipFilter::default()).unwrap();
        assert!(!clips[0].pinned());
    }

    #[test]
    fn search_groups_copy_buffers() {
        let repo = ClipRepository::open_in_memory().unwrap();

        let a = repo
            .add_content(&text_formats("alpha note"), 0, true)
            .unwrap();
        let b = repo
            .add_content(&text_formats("beta image"), 0, true)
            .unwrap();
        let group_id = repo.create_group("Work", 0).unwrap();
        assert!(group_id > 0);
        assert!(repo.move_clip_to_group(a, group_id).unwrap());

        assert_eq!(repo.clips(&ClipFilter::default()).unwrap().len(), 2);
        let in_group = repo
            .clips(&ClipFilter {
                parent_id: group_id,
                ..ClipFilter::default()
            })
            .unwrap();
        assert_eq!(in_group.len(), 1);
        assert_eq!(in_group[0].id, a);

        let groups = repo
            .clips(&ClipFilter {
                parent_id: -1,
                include_groups: true,
                limit: 0,
            })
            .unwrap();
        assert!(groups
            .iter()
            .any(|clip| clip.is_group && clip.id == group_id && clip.text == "Work"));
        assert!(repo.rename_group(group_id, "Personal").unwrap());
        assert_eq!(repo.clip_by_id(group_id).unwrap().unwrap().text, "Personal");

        let found = repo
            .search(
                &SearchOptions {
                    query: "alpha".into(),
                    ..SearchOptions::default()
                },
                &ClipFilter::default(),
            )
            .unwrap();
        assert_eq!(found.len(), 1);
        assert_eq!(found[0].id, a);

        assert!(repo.assign_copy_buffer(2, b).unwrap());
        let buffers = repo.clips_in_copy_buffer(2).unwrap();
        assert_eq!(buffers.len(), 1);
        assert_eq!(buffers[0].id, b);
        assert_eq!(repo.copy_buffer_of(b).unwrap(), vec![2]);
        assert!(repo.remove_from_copy_buffer(2, b).unwrap());
        assert!(repo.clips_in_copy_buffer(2).unwrap().is_empty());

        assert!(repo.mark_pasted(b).unwrap());
        assert!(repo.clip_by_id(b).unwrap().unwrap().last_paste_date > 0);

        let stats = repo.stats().unwrap();
        assert_eq!(stats.clip_count, 2);
        assert_eq!(stats.group_count, 1);
        assert!(stats.format_bytes > 0);
        assert!(stats.oldest_date > 0);
        assert!(stats.newest_date >= stats.oldest_date);

        assert!(repo.delete_all_clips().unwrap() >= 2);
        assert_eq!(repo.count_clips(false).unwrap(), 0);
    }

    #[test]
    fn prune_limits() {
        let repo = ClipRepository::open_in_memory().unwrap();

        let make_clip = |text: &str, date: i64, extra: usize| {
            let mut content = ClipContent {
                text: text.to_string(),
                ..ClipContent::default()
            };
            if extra > 0 {
                content
                    .custom_formats
                    .insert("Blob".into(), vec![7u8; extra]);
            }
            let mut clip = Clip {
                text: text.to_string(),
                quick_paste_text: text.to_string(),
                date,
                clip_order: date as f64,
                ..Clip::default()
            };
            clip.formats = content_to_format_map(&content)
                .into_iter()
                .map(|(name, data)| ClipFormat { name, data })
                .collect();
            clip
        };

        let old_pinned = repo.add_clip(&make_clip("old", 1000, 0), false).unwrap();
        let middle = repo.add_clip(&make_clip("middle", 2000, 0), false).unwrap();
        let newest = repo.add_clip(&make_clip("newest", 3000, 0), false).unwrap();
        assert!(repo.set_pinned(old_pinned, true).unwrap());

        assert_eq!(repo.prune(2, 0).unwrap(), 1);
        assert_eq!(repo.count_clips(false).unwrap(), 2);
        assert!(repo.clip_by_id(middle).unwrap().is_none());
        assert!(repo.clip_by_id(old_pinned).unwrap().is_some());
        assert!(repo.clip_by_id(newest).unwrap().is_some());

        repo.add_clip(&make_clip("big", 4000, 5000), false).unwrap();
        assert!(repo.total_data_bytes().unwrap() > 4000);
        repo.prune(0, 1000).unwrap();
        assert!(repo.total_data_bytes().unwrap() <= 1000);
        assert!(repo.clip_by_id(old_pinned).unwrap().is_some());

        assert_eq!(repo.prune(0, 0).unwrap(), 0);
    }

    #[test]
    fn sync_export_and_import() {
        let source = ClipRepository::open_in_memory().unwrap();
        let older = source
            .add_clip(
                &Clip {
                    date: 1_000,
                    text: "older".into(),
                    quick_paste_text: "older".into(),
                    formats: vec![ClipFormat {
                        name: "CF_UNICODETEXT".into(),
                        data: vec![1, 2],
                    }],
                    ..Clip::default()
                },
                false,
            )
            .unwrap();
        let newer = source
            .add_clip(
                &Clip {
                    date: 2_000,
                    text: "newer".into(),
                    quick_paste_text: "newer".into(),
                    formats: vec![ClipFormat {
                        name: "CF_UNICODETEXT".into(),
                        data: vec![3, 4],
                    }],
                    ..Clip::default()
                },
                false,
            )
            .unwrap();
        // 分组不参与同步。
        source.create_group("group", 0).unwrap();

        assert_eq!(source.sync_count(0).unwrap(), 2);
        let page = source.sync_page(0, 0, 1).unwrap();
        assert_eq!(page.len(), 1);
        assert_eq!(page[0].id, older);
        let rest = source.sync_page(1_500, 0, 10).unwrap();
        assert_eq!(rest.len(), 1);
        assert_eq!(rest[0].id, newer);

        let target = ClipRepository::open_in_memory().unwrap();
        for clip in source.sync_page(0, 0, 10).unwrap() {
            assert!(target.import_clip(&clip).unwrap().is_some());
        }
        assert_eq!(target.count_clips(false).unwrap(), 2);
        // 再拉一次全部跳过，而且不会改写本地时间。
        for clip in source.sync_page(0, 0, 10).unwrap() {
            assert!(target.import_clip(&clip).unwrap().is_none());
        }
        assert_eq!(target.count_clips(false).unwrap(), 2);
        let dates: Vec<i64> = target
            .clips(&ClipFilter::default())
            .unwrap()
            .iter()
            .map(|clip| clip.date)
            .collect();
        assert_eq!(dates, vec![2_000, 1_000]);
    }

    #[test]
    fn export_import_xml() {
        let repo = ClipRepository::open_in_memory().unwrap();
        let content = ClipContent {
            text: "export me & <keep>".into(),
            files: vec!["/tmp/file.txt".into()],
            ..ClipContent::default()
        };
        let id = repo
            .add_content(&content_to_format_map(&content), 0, true)
            .unwrap();
        assert!(id > 0);

        let xml = repo.export_xml().unwrap();
        assert!(xml.contains("RDittoExport"));

        let target = ClipRepository::open_in_memory().unwrap();
        assert_eq!(target.import_xml(&xml).unwrap(), 1);
        let clips = target.clips(&ClipFilter::default()).unwrap();
        assert_eq!(clips.len(), 1);
        assert_eq!(clips[0].text, content.text);
        let restored = format_map_to_content(&clips[0].format_map());
        assert_eq!(restored.files, content.files);
        assert!(restored.files.len() == 1);
        assert!(clips[0].formats.iter().any(|f| f.name == FORMAT_HDROP));
    }
}
