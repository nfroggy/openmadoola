/* db.h: "database" handler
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

#pragma once
#include "constants.h"

typedef struct {
    char *name;
    Uint32 dataLen;
    Uint8 *data;
} DBEntry;

typedef struct {
    const char *filename;
    int numEntries;
    int allocedEntries;
    DBEntry *entries;
} DBState;

/**
 * @brief Allocates a DBState and populates it if a valid db exists on disk
 * @param db the db pointer to to populate
 * @param filename the file to load
 */
int DB_Init(DBState **db, const char *filename);

/**
 * @brief Frees a DBState from memory
 * @param db the DBState to close
 */
void DB_Close(DBState *db);

/**
 * @brief Finds the given db item
 * @param db the db to search
 * @param name item name to look for
 * @returns either a DBEntry pointer or NULL if it couldn't be found
 */
DBEntry *DB_Find(DBState *db, const char *name);

/**
 * @brief Saves the db to disk
 * @param db the db to save
 */
void DB_Save(DBState *db);

/**
 * @brief Sets the given db item to the given data, creating it if necessary
 * @param db the db to use
 * @param name item name
 * @param data data to write
 * @param dataLen size of data in bytes
 */
void DB_Set(DBState *db, const char *name, Uint8 *data, Uint32 dataLen);

void DB_SetSint8(DBState *db, const char *name, Sint8 num);
void DB_SetUint8(DBState *db, const char *name, Uint8 num);
void DB_SetSint16(DBState *db, const char *name, Sint16 num);
void DB_SetUint16(DBState *db, const char *name, Uint16 num);
int DB_Get(DBState *db, const char *name, Uint8 *out, Uint32 outLen);
int DB_GetSint8(DBState *db, const char *name, Sint8 *out);
int DB_GetUint8(DBState *db, const char *name, Uint8 *out);
int DB_GetSint16(DBState *db, const char *name, Sint16 *out);
int DB_GetUint16(DBState *db, const char *name, Uint16 *out);
