#include "cbase.h"
#include "c_stickers.h"
#include <vgui/ISurface.h>
#include "filesystem.h"
#include "tier0/memdbgon.h"

using namespace vgui;

static CStickerManager s_Stickers;
CStickerManager* GetStickers() { return &s_Stickers; }

void CStickerManager::Load()
{
    if (m_bLoaded)
        return;
    m_bLoaded = true;

    FileFindHandle_t h;
    const char* file = filesystem->FindFirst("materials/vgui/stickers/*.vmt", &h);
    while (file && m_List.Count() < MAX_STICKERS)
    {
        Sticker_t s;
        V_StripExtension(file, s.name, sizeof(s.name));
        V_strlower(s.name);
        s.texture = -1;
        m_List.AddToTail(s);
        file = filesystem->FindNext(h);
    }
    filesystem->FindClose(h);
}

int CStickerManager::Find(const char* name)
{
    Load();
    for (int i = 0; i < m_List.Count(); i++)
        if (!V_stricmp(m_List[i].name, name))
            return i;
    return -1;
}

int CStickerManager::GetTexture(int index)
{
    Load();
    if (index < 0 || index >= m_List.Count())
        return -1;

    Sticker_t& s = m_List[index];
    if (s.texture == -1)
    {
        char path[128];
        V_snprintf(path, sizeof(path), "vgui/stickers/%s", s.name);
        s.texture = surface()->CreateNewTextureID();
        surface()->DrawSetTextureFile(s.texture, path, true, false);
    }
    return s.texture;
}