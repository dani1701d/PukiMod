#pragma once
#include "utlvector.h"

#define STICKER_BASE    0xE000   // начало диапазона маркеров (Private Use Area)
#define STICKER_SIZE    200
#define MAX_STICKERS    256

class CStickerManager
{
public:
    void Load();                              // сканирует materials/vgui/stickers/*.vmt
    int  Find(const char* name);            // индекс или -1
    int  GetTexture(int index);             // texture id для vgui surface

private:
    struct Sticker_t
    {
        char name[64];
        int  texture;                         // -1 пока не создана
    };
    CUtlVector<Sticker_t> m_List;
    bool m_bLoaded = false;
};

CStickerManager* GetStickers();