/* save.c: Save file handler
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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bg.h"
#include "buffer.h"
#include "constants.h"
#include "db.h"
#include "demo.h"
#include "file.h"
#include "game.h"
#include "item.h"
#include "joy.h"
#include "lucia.h"
#include "mainmenu.h"
#include "platform.h"
#include "save.h"
#include "sound.h"
#include "sprite.h"
#include "system.h"
#include "task.h"
#include "util.h"
#include "weapon.h"

static Uint8 savePalette[] = {
    0x0f, 0x20, 0x20, 0x20,
    0x0f, 0x0f, 0x0f, 0x0f,
    0x0f, 0x0f, 0x0f, 0x0f,
    0x0f, 0x0f, 0x0f, 0x0f,
    0x0F, 0x12, 0x16, 0x36,
    0x0F, 0x36, 0x26, 0x16,
    0x0f, 0x0f, 0x0f, 0x0f,
    0x0f, 0x0f, 0x0f, 0x0f,
};

#define NUM_FILES 3
static DBState *files[NUM_FILES];
static int currFile;

static void Save_Migrate(Buffer *buf, DBState *db) {
    int cursor = 0;
    DB_Set(db, "maxHealth", buf->data + cursor, 2);
    cursor += 2;
    DB_Set(db, "maxMagic", buf->data + cursor, 2);
    cursor += 2;
    DB_Set(db, "highestReachedStage", buf->data + cursor, 1);
    cursor++;
    DB_Set(db, "keywordDisplay", buf->data + cursor, 1);
    cursor++;
    DB_Set(db, "orbCollected", buf->data + cursor, 1);
    cursor++;
    DB_Set(db, "weaponLevels", buf->data + cursor, 7);
    cursor += 7;
    DB_Set(db, "bootsLevel", buf->data + cursor, 1);
    cursor++;
    DB_Set(db, "itemsCollected", buf->data + cursor, 8);
    cursor += 8;
    DB_Set(db, "bossDefeated", buf->data + cursor, 16);
    cursor += 16;
    if (buf->dataSize > cursor) {
        DB_Set(db, "magic", buf->data + cursor, 2);
        cursor += 2;
    }
    else {
        // default value
        Uint8 magicVal[2];
        Util_SaveSint16(1000, magicVal);
        DB_Set(db, "magic", magicVal, 2);
    }
    DB_Save(db);
}

static void Save_Serialize(DBState *db) {
    DB_SetSint16(db, "maxHealth", maxHealth);
    DB_SetSint16(db, "magic", magic);
    DB_SetSint16(db, "maxMagic", maxMagic);
    DB_SetUint8(db, "highestReachedStage", highestReachedStage);
    DB_SetSint8(db, "keywordDisplay", keywordDisplay);
    DB_SetUint8(db, "orbCollected", orbCollected);
    DB_Set(db, "weaponLevels", weaponLevels, NUM_WEAPONS);
    DB_SetUint8(db, "bootsLevel", bootsLevel);
    DB_Set(db, "itemsCollected", itemsCollected, ARRAY_LEN(itemsCollected));
    DB_Set(db, "bossDefeated", bossDefeated, ARRAY_LEN(bossDefeated));
}

static int Save_Deserialize(DBState *db) {
    if (!DB_GetSint16(db, "maxHealth", &maxHealth)) { return 0; }
    if (!DB_GetSint16(db, "magic", &magic)) { return 0; }
    if (!DB_GetSint16(db, "maxMagic", &maxMagic)) { return 0; }
    if (!DB_GetUint8(db, "highestReachedStage", &highestReachedStage)) { return 0; }
    if (!DB_GetSint8(db, "keywordDisplay", &keywordDisplay)) { return 0; }
    if (!DB_GetUint8(db, "orbCollected", &orbCollected)) { return 0; }
    if (!DB_Get(db, "weaponLevels", weaponLevels, NUM_WEAPONS)) { return 0; }
    if (!DB_GetUint8(db, "bootsLevel", &bootsLevel)) { return 0; }
    DBEntry *entry = DB_Find(db, "itemsCollected");
    if (entry) {
        memset(itemsCollected, 0, sizeof(itemsCollected));
        memcpy(itemsCollected, entry->data, entry->dataLen);
    }
    else {
        return 0;
    }
    if (!DB_Get(db, "bossDefeated", bossDefeated, ARRAY_LEN(bossDefeated))) { return 0; }

    return 1;
}

void Save_SaveFile(void) {
    char filename[20];
    snprintf(filename, sizeof(filename), "file%d.db", currFile + 1);

    if (!files[currFile]) {
        DB_Init(&files[currFile], filename);
    }
    Save_Serialize(files[currFile]);
}

void Save_EraseFile(int num) {
    if (files[num]) {
        DB_Close(files[num]);
        files[num] = NULL;
        char filename[20];
        snprintf(filename, sizeof(filename), "file%d.sav", num + 1);
        File_Remove(filename);
    }
}

void Save_Init(void) {
    char dbFilename[20];
    char savFilename[20];
    for (int i = 0; i < NUM_FILES; i++) {
        snprintf(dbFilename, sizeof(dbFilename), "file%d.db", i + 1);
        snprintf(savFilename, sizeof(savFilename), "file%d.sav", i + 1);

        // first, try database
        if (File_Exists(dbFilename)) {
            DB_Init(&files[i], dbFilename);
        }
        // else try loading old format save file
        else if (File_Exists(savFilename)) {
            FILE *fp = File_Open(savFilename, "rb");
            Buffer *buf = Buffer_InitFromFile(fp);
            fclose(fp);
            DB_Init(&files[i], dbFilename);
            Save_Migrate(buf, files[i]);
            Buffer_Destroy(buf);
        }
        else {
            files[i] = NULL;
        }
    }
}

static void Save_DrawLucia(Sint16 x, Sint16 y, Uint16 tile) {
    Sprite luciaSpr = { 0 };
    luciaSpr.x = x - BG_CENTERED_X;
    luciaSpr.y = y;
    luciaSpr.size = SPRITE_16X16;
    luciaSpr.tile = tile;
    luciaSpr.palette = 0;
    luciaSpr.mirror = H_MIRROR;
    Sprite_Draw(&luciaSpr, NULL);
    luciaSpr.tile += 2;
    luciaSpr.y += 16;
    Sprite_Draw(&luciaSpr, NULL);
}

static Uint16 luciaRunTiles[] = {
    0x4, 0x8, 0xc, 0x8,
};

// menu indices
#define ERASE_INDEX NUM_FILES
#define MAIN_MENU_INDEX (ERASE_INDEX + 1)

// position defines
#define HEADER_X 10
#define HEADER_Y 2

#define ERASE_X 10
#define ERASE_Y 23
#define ERASE_Y_PX (ERASE_Y * 8)
#define ERASE_SPACING 3
#define ERASE_SPACING_PX (ERASE_SPACING * 8)

#define TITLE_X 10
#define TITLE_Y (ERASE_Y + ERASE_SPACING)

#define SAVE_X 8
#define SAVE_Y 6
#define SAVE_Y_PX (SAVE_Y * 8)
#define SAVE_SPACING 6
#define SAVE_SPACING_PX (SAVE_SPACING * 8)

#define LUCIA_X_PX 48
#define LUCIA_Y_PX (SAVE_Y_PX - 16)

void Save_Screen(void) {
    int erase = 0;
    int cursor = currFile;
    int stages[NUM_FILES];
    int highestStages[NUM_FILES];
    Sprite cursorSpr = { 0 };

    Sound_Reset();
    BG_Clear();
    BG_Scroll(BG_CENTERED_X, 0);
    BG_SetAllPalettes(savePalette);
    Sprite_SetAllPalettes(savePalette + 16);
    for (int i = 0; i < NUM_FILES; i++) {
        if (files[i]) {
            Save_Deserialize(files[i]);
            stages[i] = highestReachedStage;
            highestStages[i] = stages[i];
        }
    }

    while (1) {
        Sprite_ClearList();

        // cursor movement (with wraparound)
        if (joyEdge & JOY_UP) {
            cursor--;
            if (cursor < 0) { cursor = MAIN_MENU_INDEX; }
            Sound_Play(SFX_MENU);
        }
        if (joyEdge & (JOY_DOWN | JOY_SELECT)) {
            cursor++;
            if (cursor > MAIN_MENU_INDEX) { cursor = 0; }
            Sound_Play(SFX_MENU);
        }

        if (!erase) {
            cursorSpr.size = SPRITE_8X16;
            cursorSpr.tile = 0xee;
            cursorSpr.palette = 1;
            cursorSpr.mirror = 0;
        }
        else {
            cursorSpr.size = SPRITE_8X16;
            cursorSpr.tile = 0x48;
            cursorSpr.palette = 0;
            cursorSpr.mirror = H_MIRROR;
        }
        // first 3 positions = save files, last = "erase game" text
        if (cursor < NUM_FILES) {
            if (files[cursor] && !erase) {
                if (joyEdge & JOY_LEFT) {
                    stages[cursor]--;
                    stages[cursor] = MAX(stages[cursor], 0);
                    Sound_Play(SFX_MENU);
                }
                if (joyEdge & JOY_RIGHT) {
                    stages[cursor]++;
                    stages[cursor] = MIN(stages[cursor], highestStages[cursor]);
                    Sound_Play(SFX_MENU);
                }
            }
            // move the cursor over if there's a file
            cursorSpr.x = (files[cursor] ? 30 : 80) - BG_CENTERED_X;
            cursorSpr.y = (SAVE_Y_PX - 5) + (cursor * SAVE_SPACING_PX);
        }
        else {
            cursorSpr.x = 72 - BG_CENTERED_X;
            cursorSpr.y = (ERASE_Y_PX - 5) + ((cursor - NUM_FILES) * ERASE_SPACING_PX);
        }
        Sprite_Draw(&cursorSpr, NULL);

        // draw the text
        if (!erase) {
            BG_Print(HEADER_X, HEADER_Y, 0, "Select Game");
            BG_Print(ERASE_X,  ERASE_Y,  0, "Erase File");
            BG_Print(TITLE_X,  TITLE_Y,  0, "Main Menu");
        }
        else {
            BG_Print(HEADER_X, HEADER_Y, 0, "Erase File ");
            BG_Print(ERASE_X,  ERASE_Y,  0, "Cancel    ");
            BG_Print(TITLE_X,  TITLE_Y,  0, "Main Menu");
        }

        // draw save file text
        for (int i = 0; i < NUM_FILES; i++) {
            if (files[i]) {
                BG_Print(SAVE_X, (i * SAVE_SPACING) + SAVE_Y, 0, "File %d   Stage - %2u -", i + 1, stages[i] + 1);
                // if the save file exists, draw a Lucia sprite for it
                Save_DrawLucia(LUCIA_X_PX, (i * SAVE_SPACING_PX) + LUCIA_Y_PX, 0);
            }
            else {
                BG_Print(SAVE_X, (i * SAVE_SPACING) + SAVE_Y, 0, "   New Game            ");
            }
        }

        BG_Display();
        Sprite_Display();
        Task_Yield();

        if (joyEdge & (JOY_A | JOY_START)) {
            // toggle normal/erase mode
            if (cursor == ERASE_INDEX) {
                erase ^= 1;
                cursor = 0;
            }
            // return to main menu
            else if (cursor == MAIN_MENU_INDEX) {
                Task_Switch(MainMenu_Run);
            }
            // selected a file to erase
            else if (erase) {
                Save_EraseFile(cursor);
                erase = 0;
                cursor = 0;
            }
            // selected a file to play
            else { break; }
        }
    }

    currFile = cursor;
    if (files[cursor]) {
        // lucia running offscreen animation
        Sint16 luciaX = LUCIA_X_PX;
        int frames = 0;
        while (luciaX < 256) {
            Sprite_ClearList();
            Sprite_Draw(&cursorSpr, NULL);
            frames++;
            for (int i = 0; i < NUM_FILES; i++) {
                if (i == currFile) {
                    Save_DrawLucia(luciaX, (i * SAVE_SPACING_PX) + LUCIA_Y_PX, luciaRunTiles[(frames >> 3) & 3]);
                }
                else if (files[i]) {
                    Save_DrawLucia(LUCIA_X_PX, (i * SAVE_SPACING_PX) + LUCIA_Y_PX, 0);
                }
            }
            luciaX += 3;
            BG_Display();
            Sprite_Display();
            Task_Yield();
            if (joyEdge & JOY_START) { break; }
        }

        Save_Deserialize(files[cursor]);
        stage = stages[cursor];
        Task_Switch(Game_LoadGame);
    }
    Task_Switch(Game_NewGame);
}
