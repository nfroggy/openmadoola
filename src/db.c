/* db.c: "database" handler (more like a crappy version of RIFF i guess)
 * Copyright (c) 2023-2026 Nathan Misner
 *
 * This file is part of OpenMadoola.
 *
 * OpenMadoola is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the Free
 * Software Foundation; either version 2 of the License, or (at your option)
 * any later version.
 *
 * OpenMadoola is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with OpenMadoola. If not, see <https://www.gnu.org/licenses/>.
 */

// db file spec
// Uint32: num entries
// each entry:
// Uint8: name length
// name
// Uint32: data length
// data

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "alloc.h"
#include "constants.h"
#include "db.h"
#include "file.h"
#include "platform.h"
#include "util.h"

static Uint8 *DB_Add(DBState *db, const char *name, Uint32 dataLen) {
    if (db->numEntries >= db->allocedEntries) {
        db->allocedEntries *= 2;
        db->entries = omrealloc(db->entries, db->allocedEntries * sizeof(DBEntry));
    }

    db->entries[db->numEntries].name = ommalloc(strlen(name) + 1);
    strcpy(db->entries[db->numEntries].name, name);
    db->entries[db->numEntries].dataLen = dataLen;
    db->entries[db->numEntries].data = ommalloc(dataLen);
    return db->entries[db->numEntries++].data;
}

DBEntry *DB_Find(DBState *db, const char *name) {
    // probably should change this if we ever go above ~50 entries (aka never)
    for (int i = 0; i < db->numEntries; i++) {
        if (strcmp(db->entries[i].name, name) == 0) {
            return &db->entries[i];
        }
    }
    return NULL;
}

void DB_Set(DBState *db, const char *name, Uint8 *data, Uint32 dataLen) {
    DBEntry *entry = DB_Find(db, name);
    if (entry) {
        if (entry->dataLen != dataLen) {
            free(entry->data);
            entry->data = ommalloc(dataLen);
            entry->dataLen = dataLen;
        }
        memcpy(entry->data, data, dataLen);
    }
    else {
        Uint8 *dbData = DB_Add(db, name, dataLen);
        memcpy(dbData, data, dataLen);
    }
}

void DB_SetSint8(DBState *db, const char *name, Sint8 num) {
    DB_Set(db, name, (Uint8 *)&num, 1);
}

void DB_SetUint8(DBState *db, const char *name, Uint8 num) {
    DB_Set(db, name, &num, 1);
}

void DB_SetSint16(DBState *db, const char *name, Sint16 num) {
    Uint8 data[2];
    Util_SaveSint16(num, data);
    DB_Set(db, name, data, 2);
}

void DB_SetUint16(DBState *db, const char *name, Uint16 num) {
    Uint8 data[2];
    Util_SaveUint16(num, data);
    DB_Set(db, name, data, 2);
}

int DB_Get(DBState *db, const char *name, Uint8 *out, Uint32 outLen) {
    DBEntry *entry = DB_Find(db, name);
    if (entry && entry->dataLen == outLen) {
        memcpy(out, entry->data, outLen);
        return 1;
    }
    return 0;
}

int DB_GetSint8(DBState *db, const char *name, Sint8 *out) {
    return DB_Get(db, name, (Uint8 *)out, 1);
}

int DB_GetUint8(DBState *db, const char *name, Uint8 *out) {
    return DB_Get(db, name, out, 1);
}

int DB_GetSint16(DBState *db, const char *name, Sint16 *out) {
    DBEntry *entry = DB_Find(db, name);
    if (entry && (entry->dataLen == 2)) {
        *out = Util_LoadSint16(entry->data);
        return 1;
    }
    return 0;
}

int DB_GetUint16(DBState *db, const char *name, Uint16 *out) {
    DBEntry *entry = DB_Find(db, name);
    if (entry && (entry->dataLen == 2)) {
        *out = Util_LoadUint16(entry->data);
        return 1;
    }
    return 0;
}

static int DB_Validate(const char *filename) {
    FILE *fp = File_Open(filename, "rb");
    if (!fp) {
        return 0;
    }

    fseek(fp, 0, SEEK_END);
    int size = ftell(fp);
    rewind(fp);
    Uint8 name[256];

    // file size has to be at least 4 bytes due to entry count
    if (size < 4) {
        goto fail;
    }
    Uint32 numEntries = File_ReadUint32BE(fp);
    for (Uint32 i = 0; i < numEntries; i++) {
        Uint8 nameLen = fgetc(fp);
        // make sure name doesn't extend past the file
        if ((ftell(fp) + nameLen) > size) {
            goto fail;
        }
        fread(name, 1, nameLen, fp);
        // make sure string length matches file
        if (name[nameLen - 1] != '\0') {
            goto fail;
        }
        // make sure name is valid ascii
        for (int j = 0; j < nameLen; j++) {
            if (name[j] >= 0x80) {
                goto fail;
            }
        }
        // make sure data length doesn't extend past the file
        if ((ftell(fp) + 4) > size) {
            goto fail;
        }
        Uint32 dataLen = File_ReadUint32BE(fp);
        if ((ftell(fp) + dataLen) > size) {
            goto fail;
        }
        fseek(fp, dataLen, SEEK_CUR);
    }

    // make sure we're at the end of the file
    if (ftell(fp) != size) {
        goto fail;
    }

    return 1;

fail:
    fclose(fp);
    return 0;
}

int DB_Init(DBState **out, const char *filename) {
    *out = ommalloc(sizeof(DBState));
    DBState *db = *out;
    db->allocedEntries = 10;
    db->entries = ommalloc(db->allocedEntries * sizeof(DBEntry));
    db->numEntries = 0;
    char *filename_copy = ommalloc(strlen(filename) + 1);
    strcpy(filename_copy, filename);
    db->filename = filename_copy;

    // make sure the db is valid before trying to load it
    if (!DB_Validate(filename)) {
        return 0;
    }

    // load db file from disk
    FILE *fp = File_Open(db->filename, "rb");
    if (fp) {
        // name can't be more than 256 bytes because of the length field
        char name[256];
        Uint32 dataBuffSize = 256;
        Uint8 *dataBuff = ommalloc(dataBuffSize);
        Uint32 savedEntries = File_ReadUint32BE(fp);
        for (Uint32 i = 0; i < savedEntries; i++) {
            Uint8 nameLen = fgetc(fp);
            fread(name, 1, nameLen, fp);
            Uint32 dataLen = File_ReadUint32BE(fp);
            if (dataLen > dataBuffSize) {
                dataBuffSize = dataLen;
                dataBuff = omrealloc(dataBuff, dataBuffSize);
            }
            fread(dataBuff, 1, dataLen, fp);
            DB_Set(db, name, dataBuff, dataLen);
        }
        free(dataBuff);
        fclose(fp);
    }

    return 1;
}

void DB_Close(DBState *db) {
    for (int i = 0; i < db->numEntries; i++) {
        free(db->entries[i].name);
        free(db->entries[i].data);
    }
    free(db->entries);
    free(db);
}

void DB_Save(DBState *db) {
    FILE *fp = File_Open(db->filename, "wb");
    if (!fp) {
        Platform_ShowError("Couldn't open %s for writing", db->filename);
        return;
    }

    File_WriteUint32BE((Uint32)db->numEntries, fp);
    for (int i = 0; i < db->numEntries; i++) {
        // add 1 for the NUL terminator
        Uint8 nameLen = (Uint8)strlen(db->entries[i].name) + 1;
        fputc(nameLen, fp);
        fwrite(db->entries[i].name, 1, nameLen, fp);
        File_WriteUint32BE(db->entries[i].dataLen, fp);
        fwrite(db->entries[i].data, 1, db->entries[i].dataLen, fp);
    }
    fclose(fp);
}
