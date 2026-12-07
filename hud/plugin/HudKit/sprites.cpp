// HudKit sprites: images that a script can move, turn, scale and tint.
//
// HudKit draws the sprites with OpenGL immediately before the game shows the
// frame. It replaces SwapBuffers in the import table of Tribes.exe. The game
// calls SwapBuffers at the end of OpenGL::Surface::flip (FUN_00424dc0).
// Sprites show on top of all other HUD art.
//
// Console functions:
//   Sprite::new(file)                    Make a sprite. Returns the sprite id, or -1.
//   Sprite::delete(id)                   Remove the sprite.
//   Sprite::clear()                      Remove all sprites.
//   Sprite::setImage(id, file)           Show a different image.
//   Sprite::setPosition(id, x, y)        Screen pixels of the top-left corner (before the turn).
//   Sprite::setRotation(id, degrees)     Turn clockwise around the center of the sprite.
//   Sprite::setScale(id, sx [, sy])      1 is the image size. If you give no sy, sy = sx.
//   Sprite::setColor(id, r, g, b [, a])  Multiply the image by this color. Values are 0 to 1.
//   Sprite::setFrame(id [, x, y, w, h])  Show only this part of the image (sprite sheets).
//                                        With no x, y, w, h, show all of the image.
//   Sprite::setLayer(id, layer)          Higher layers show on top of lower layers.
//   Sprite::setVisible(id, true|false)
//   Sprite::setSmooth(id, true|false)    true: smooth edges. false (default): sharp pixels.
//
// Images: .png files only (24-bit or 32-bit after the game reads them). The search
// is the same as for <B> bitmaps in HUD text.

#include "pch.h"
#include "tribes_140.h"
#include <gl/GL.h>
#include <math.h>
#include <map>
#include <string>
#include <vector>
#include <algorithm>

// From hudkit.cpp.
void* HudKit_loadResource(const char* file, void** rmOut);
void HudKit_unlockResource(void* rm, void* object);

#define HK_FUNCTION(fn) static const char* __cdecl fn(void*, int, int argc, const char** argv)
#define HK_ARGS() argc--; argv++

struct Texture {
	GLuint name = 0;      // 0: not loaded yet
	bool failed = false;  // true: do not try to load it again
	int width = 0, height = 0;          // image size
	int texWidth = 0, texHeight = 0;    // texture size (powers of 2)
};

struct Sprite {
	std::string file;
	float x = 0, y = 0;
	float degrees = 0;
	float scaleX = 1, scaleY = 1;
	float color[4] = { 1, 1, 1, 1 };
	bool useFrame = false;
	int frame[4] = { 0, 0, 0, 0 };      // x, y, w, h in image pixels
	int layer = 0;
	bool visible = true;
	bool smooth = false;
	int order = 0;                       // creation order: the tie break for one layer
};

static std::map<std::string, Texture> sTextures;   // key: file name in lower case
static std::map<int, Sprite> sSprites;
static int sNextId = 1;
static int sNextOrder = 0;
static char sReturn[32];

// Texture names come from a high range. The game can choose its own texture
// names without glGenTextures, so HudKit does not use low names.
static GLuint sNextTextureName = 0x48550000;

static std::string lowerCase(const char* s) {
	std::string out(s);
	for (auto& c : out)
		c = (char)tolower((unsigned char)c);
	return out;
}

static bool isTrue(const char* s) {
	return !_stricmp(s, "true") || atoi(s) != 0;
}

static int powerOf2(int n) {
	int p = 1;
	while (p < n)
		p <<= 1;
	return p;
}

// Load the image and send it to OpenGL. Call this only when the OpenGL context is
// current (in the SwapBuffers hook).
static Texture* getTexture(const std::string& file) {
	Texture& tex = sTextures[lowerCase(file.c_str())];
	if (tex.name || tex.failed)
		return tex.failed ? 0 : &tex;
	tex.failed = true;

	void* rm = 0;
	char* object = (char*)HudKit_loadResource(file.c_str(), &rm);
	if (!object)
		return 0;
	// GFXBitmap from the 1.40 PNG reader (00418770): width +0x10, height +0x14,
	// bit depth +0x1c, image size in bytes +0x20, pixels +0x28 (rows top to bottom).
	char* bitmap = *(char**)(object + 0x14);
	if (bitmap) {
		int w = *(int*)(bitmap + 0x10);
		int h = *(int*)(bitmap + 0x14);
		int depth = *(int*)(bitmap + 0x1c);
		int bytes = *(int*)(bitmap + 0x20);
		const unsigned char* pixels = *(const unsigned char**)(bitmap + 0x28);
		if (w > 0 && h > 0 && pixels && (depth == 24 || depth == 32)) {
			int rowBytes = bytes / h;
			int step = depth / 8;
			tex.width = w;
			tex.height = h;
			tex.texWidth = powerOf2(w);
			tex.texHeight = powerOf2(h);
			// Copy to RGBA in a power-of-2 buffer. Old OpenGL drivers need powers of 2.
			std::vector<unsigned char> rgba(tex.texWidth * tex.texHeight * 4, 0);
			for (int row = 0; row < h; row++) {
				const unsigned char* src = pixels + row * rowBytes;
				unsigned char* dst = &rgba[row * tex.texWidth * 4];
				for (int col = 0; col < w; col++, src += step, dst += 4) {
					dst[0] = src[0];
					dst[1] = src[1];
					dst[2] = src[2];
					dst[3] = (step == 4) ? src[3] : 255;
				}
			}
			tex.name = sNextTextureName++;
			glBindTexture(GL_TEXTURE_2D, tex.name);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, tex.texWidth, tex.texHeight, 0,
				GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
			tex.failed = false;
		}
		else
			Tribes::Echo("HudKit: %s is not a 24-bit or 32-bit image.", file.c_str());
	}
	HudKit_unlockResource(rm, object);
	return tex.failed ? 0 : &tex;
}

typedef void (APIENTRY* ActiveTextureFn)(GLenum);

static void drawSprites(HDC dc) {
	bool any = false;
	for (auto& it : sSprites)
		if (it.second.visible) {
			any = true;
			break;
		}
	if (!any)
		return;

	RECT client;
	if (!GetClientRect(WindowFromDC(dc), &client))
		return;
	int screenW = client.right - client.left;
	int screenH = client.bottom - client.top;

	// Keep the state of the game. Put it back after the sprites.
	glPushAttrib(GL_ALL_ATTRIB_BITS);
	glMatrixMode(GL_TEXTURE);
	glPushMatrix();
	glLoadIdentity();
	glMatrixMode(GL_PROJECTION);
	glPushMatrix();
	glLoadIdentity();
	glOrtho(0, screenW, screenH, 0, -1, 1);
	glMatrixMode(GL_MODELVIEW);
	glPushMatrix();
	glLoadIdentity();

	// Use texture unit 0 only. The game can leave a second unit on.
	static ActiveTextureFn activeTexture = (ActiveTextureFn)wglGetProcAddress("glActiveTextureARB");
	if (activeTexture) {
		activeTexture(0x84C1);   // GL_TEXTURE1
		glDisable(GL_TEXTURE_2D);
		activeTexture(0x84C0);   // GL_TEXTURE0
	}
	glViewport(0, 0, screenW, screenH);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_CULL_FACE);
	glDisable(GL_LIGHTING);
	glDisable(GL_FOG);
	glDisable(GL_ALPHA_TEST);
	glDisable(GL_SCISSOR_TEST);
	glDisable(GL_STENCIL_TEST);
	glEnable(GL_TEXTURE_2D);
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);

	std::vector<Sprite*> order;
	for (auto& it : sSprites)
		if (it.second.visible)
			order.push_back(&it.second);
	std::sort(order.begin(), order.end(), [](const Sprite* a, const Sprite* b) {
		return a->layer != b->layer ? a->layer < b->layer : a->order < b->order;
	});

	for (Sprite* s : order) {
		Texture* tex = getTexture(s->file);
		if (!tex)
			continue;
		int fx = 0, fy = 0, fw = tex->width, fh = tex->height;
		if (s->useFrame) {
			fx = s->frame[0]; fy = s->frame[1]; fw = s->frame[2]; fh = s->frame[3];
		}
		float u0 = float(fx) / tex->texWidth, v0 = float(fy) / tex->texHeight;
		float u1 = float(fx + fw) / tex->texWidth, v1 = float(fy + fh) / tex->texHeight;

		// The corners before the turn, relative to the center of the sprite.
		float hw = fw * s->scaleX * 0.5f, hh = fh * s->scaleY * 0.5f;
		float cx = s->x + hw, cy = s->y + hh;
		float rad = s->degrees * 3.14159265f / 180.0f;
		float c = cosf(rad), n = sinf(rad);
		float corner[4][2] = { { -hw, -hh }, { hw, -hh }, { hw, hh }, { -hw, hh } };
		float uv[4][2] = { { u0, v0 }, { u1, v0 }, { u1, v1 }, { u0, v1 } };

		glBindTexture(GL_TEXTURE_2D, tex->name);
		GLint filter = s->smooth ? GL_LINEAR : GL_NEAREST;
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
		glColor4fv(s->color);
		glBegin(GL_QUADS);
		for (int i = 0; i < 4; i++) {
			// Screen y goes down, so a positive angle turns clockwise.
			float px = cx + corner[i][0] * c - corner[i][1] * n;
			float py = cy + corner[i][0] * n + corner[i][1] * c;
			glTexCoord2f(uv[i][0], uv[i][1]);
			glVertex2f(px, py);
		}
		glEnd();
	}

	glMatrixMode(GL_MODELVIEW);
	glPopMatrix();
	glMatrixMode(GL_PROJECTION);
	glPopMatrix();
	glMatrixMode(GL_TEXTURE);
	glPopMatrix();
	glPopAttrib();
}

// ---- SwapBuffers hook ----

typedef BOOL(WINAPI* SwapBuffersFn)(HDC);
static SwapBuffersFn sRealSwapBuffers = 0;

static BOOL WINAPI hookSwapBuffers(HDC dc) {
	drawSprites(dc);
	return sRealSwapBuffers(dc);
}

// Replace gdi32 SwapBuffers in the import table of Tribes.exe.
// Find the entry by name, because a different plugin can have changed the address.
static bool hookImport() {
	char* base = (char*)GetModuleHandleA(NULL);
	IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
	IMAGE_DATA_DIRECTORY dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
	if (!dir.VirtualAddress)
		return false;
	for (IMAGE_IMPORT_DESCRIPTOR* imp = (IMAGE_IMPORT_DESCRIPTOR*)(base + dir.VirtualAddress); imp->Name; imp++) {
		if (_stricmp(base + imp->Name, "gdi32.dll") || !imp->OriginalFirstThunk)
			continue;
		IMAGE_THUNK_DATA* names = (IMAGE_THUNK_DATA*)(base + imp->OriginalFirstThunk);
		IMAGE_THUNK_DATA* addrs = (IMAGE_THUNK_DATA*)(base + imp->FirstThunk);
		for (; names->u1.AddressOfData; names++, addrs++) {
			if (names->u1.Ordinal & IMAGE_ORDINAL_FLAG)
				continue;
			IMAGE_IMPORT_BY_NAME* byName = (IMAGE_IMPORT_BY_NAME*)(base + names->u1.AddressOfData);
			if (strcmp((const char*)byName->Name, "SwapBuffers"))
				continue;
			DWORD old;
			if (!VirtualProtect(&addrs->u1.Function, sizeof(addrs->u1.Function), PAGE_READWRITE, &old))
				return false;
			sRealSwapBuffers = (SwapBuffersFn)addrs->u1.Function;
			addrs->u1.Function = (ULONG_PTR)hookSwapBuffers;
			VirtualProtect(&addrs->u1.Function, sizeof(addrs->u1.Function), old, &old);
			return true;
		}
	}
	return false;
}

// ---- Console functions ----

static Sprite* findSprite(const char* id) {
	auto it = sSprites.find(atoi(id));
	return it == sSprites.end() ? 0 : &it->second;
}

static bool imageExists(const char* file) {
	void* rm = 0;
	void* object = HudKit_loadResource(file, &rm);
	if (!object)
		return false;
	HudKit_unlockResource(rm, object);
	return true;
}

HK_FUNCTION(hk_spriteNew) {
	HK_ARGS();
	if (argc != 1) {
		Tribes::Echo("Sprite::new(file);");
		return Tribes::NegOne;
	}
	if (!imageExists(argv[0])) {
		Tribes::Echo("Sprite::new: cannot find %s", argv[0]);
		return Tribes::NegOne;
	}
	Sprite s;
	s.file = argv[0];
	s.order = sNextOrder++;
	int id = sNextId++;
	sSprites[id] = s;
	sprintf_s(sReturn, "%d", id);
	return sReturn;
}

HK_FUNCTION(hk_spriteDelete) {
	HK_ARGS();
	if (argc != 1)
		return Tribes::False;
	return sSprites.erase(atoi(argv[0])) ? Tribes::True : Tribes::False;
}

HK_FUNCTION(hk_spriteClear) {
	sSprites.clear();
	return Tribes::True;
}

HK_FUNCTION(hk_spriteSetImage) {
	HK_ARGS();
	Sprite* s = argc == 2 ? findSprite(argv[0]) : 0;
	if (!s || !imageExists(argv[1]))
		return Tribes::False;
	s->file = argv[1];
	return Tribes::True;
}

HK_FUNCTION(hk_spriteSetPosition) {
	HK_ARGS();
	Sprite* s = argc == 3 ? findSprite(argv[0]) : 0;
	if (!s)
		return Tribes::False;
	s->x = (float)atof(argv[1]);
	s->y = (float)atof(argv[2]);
	return Tribes::True;
}

HK_FUNCTION(hk_spriteSetRotation) {
	HK_ARGS();
	Sprite* s = argc == 2 ? findSprite(argv[0]) : 0;
	if (!s)
		return Tribes::False;
	s->degrees = (float)atof(argv[1]);
	return Tribes::True;
}

HK_FUNCTION(hk_spriteSetScale) {
	HK_ARGS();
	Sprite* s = (argc == 2 || argc == 3) ? findSprite(argv[0]) : 0;
	if (!s)
		return Tribes::False;
	s->scaleX = (float)atof(argv[1]);
	s->scaleY = argc == 3 ? (float)atof(argv[2]) : s->scaleX;
	return Tribes::True;
}

HK_FUNCTION(hk_spriteSetColor) {
	HK_ARGS();
	Sprite* s = (argc == 4 || argc == 5) ? findSprite(argv[0]) : 0;
	if (!s)
		return Tribes::False;
	for (int i = 0; i < 3; i++)
		s->color[i] = (float)atof(argv[1 + i]);
	s->color[3] = argc == 5 ? (float)atof(argv[4]) : 1.0f;
	return Tribes::True;
}

HK_FUNCTION(hk_spriteSetFrame) {
	HK_ARGS();
	Sprite* s = (argc == 1 || argc == 5) ? findSprite(argv[0]) : 0;
	if (!s)
		return Tribes::False;
	s->useFrame = argc == 5;
	for (int i = 0; i < 4 && s->useFrame; i++)
		s->frame[i] = atoi(argv[1 + i]);
	return Tribes::True;
}

HK_FUNCTION(hk_spriteSetLayer) {
	HK_ARGS();
	Sprite* s = argc == 2 ? findSprite(argv[0]) : 0;
	if (!s)
		return Tribes::False;
	s->layer = atoi(argv[1]);
	return Tribes::True;
}

HK_FUNCTION(hk_spriteSetVisible) {
	HK_ARGS();
	Sprite* s = argc == 2 ? findSprite(argv[0]) : 0;
	if (!s)
		return Tribes::False;
	s->visible = isTrue(argv[1]);
	return Tribes::True;
}

HK_FUNCTION(hk_spriteSetSmooth) {
	HK_ARGS();
	Sprite* s = argc == 2 ? findSprite(argv[0]) : 0;
	if (!s)
		return Tribes::False;
	s->smooth = isTrue(argv[1]);
	return Tribes::True;
}

// plugin_init calls this function (through HudKit_register).
void HudKit_registerSprites() {
	if (!hookImport())
		Tribes::Echo("HudKit: cannot find SwapBuffers. Sprites will not show.");
	Tribes::AddFunction("Sprite::new", hk_spriteNew);
	Tribes::AddFunction("Sprite::delete", hk_spriteDelete);
	Tribes::AddFunction("Sprite::clear", hk_spriteClear);
	Tribes::AddFunction("Sprite::setImage", hk_spriteSetImage);
	Tribes::AddFunction("Sprite::setPosition", hk_spriteSetPosition);
	Tribes::AddFunction("Sprite::setRotation", hk_spriteSetRotation);
	Tribes::AddFunction("Sprite::setScale", hk_spriteSetScale);
	Tribes::AddFunction("Sprite::setColor", hk_spriteSetColor);
	Tribes::AddFunction("Sprite::setFrame", hk_spriteSetFrame);
	Tribes::AddFunction("Sprite::setLayer", hk_spriteSetLayer);
	Tribes::AddFunction("Sprite::setVisible", hk_spriteSetVisible);
	Tribes::AddFunction("Sprite::setSmooth", hk_spriteSetSmooth);
}
