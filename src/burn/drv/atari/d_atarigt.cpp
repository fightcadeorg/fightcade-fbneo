// Atari GT adapter for the RageRecomp interpreter. See the backend NOTICE.
#include "burnint.h"
#include <zlib.h>

extern "C" {
#include "../../devices/ragerecomp/fbneo_namespace.h"
#include "../../devices/ragerecomp/adjust.h"
#include "../../devices/ragerecomp/controls.h"
#include "../../devices/ragerecomp/gtvid.h"
#include "../../devices/ragerecomp/machine.h"
}

static UINT8 DrvJoy[2][NBUTTONS];
static UINT8 DrvReset;
static UINT8 DrvService;
static UINT8 DrvDips;
static INT8 DrvAppliedFreePlay;

static UINT8 *DrvState;
static UINT32 DrvStateSize;

static struct BurnInputInfo PrimrageInputList[] = {
	{ "P1 Coin",     BIT_DIGITAL, DrvJoy[0] + BTN_COIN,  "p1 coin"   },
	{ "P1 Start",    BIT_DIGITAL, DrvJoy[0] + BTN_START, "p1 start"  },
	{ "P1 Up",       BIT_DIGITAL, DrvJoy[0] + BTN_UP,    "p1 up"     },
	{ "P1 Down",     BIT_DIGITAL, DrvJoy[0] + BTN_DOWN,  "p1 down"   },
	{ "P1 Left",     BIT_DIGITAL, DrvJoy[0] + BTN_LEFT,  "p1 left"   },
	{ "P1 Right",    BIT_DIGITAL, DrvJoy[0] + BTN_RIGHT, "p1 right"  },
	{ "P1 Button 1", BIT_DIGITAL, DrvJoy[0] + BTN_B1,    "p1 fire 1" },
	{ "P1 Button 2", BIT_DIGITAL, DrvJoy[0] + BTN_B2,    "p1 fire 2" },
	{ "P1 Button 3", BIT_DIGITAL, DrvJoy[0] + BTN_B3,    "p1 fire 3" },
	{ "P1 Button 4", BIT_DIGITAL, DrvJoy[0] + BTN_B4,    "p1 fire 4" },

	{ "P2 Coin",     BIT_DIGITAL, DrvJoy[1] + BTN_COIN,  "p2 coin"   },
	{ "P2 Start",    BIT_DIGITAL, DrvJoy[1] + BTN_START, "p2 start"  },
	{ "P2 Up",       BIT_DIGITAL, DrvJoy[1] + BTN_UP,    "p2 up"     },
	{ "P2 Down",     BIT_DIGITAL, DrvJoy[1] + BTN_DOWN,  "p2 down"   },
	{ "P2 Left",     BIT_DIGITAL, DrvJoy[1] + BTN_LEFT,  "p2 left"   },
	{ "P2 Right",    BIT_DIGITAL, DrvJoy[1] + BTN_RIGHT, "p2 right"  },
	{ "P2 Button 1", BIT_DIGITAL, DrvJoy[1] + BTN_B1,    "p2 fire 1" },
	{ "P2 Button 2", BIT_DIGITAL, DrvJoy[1] + BTN_B2,    "p2 fire 2" },
	{ "P2 Button 3", BIT_DIGITAL, DrvJoy[1] + BTN_B3,    "p2 fire 3" },
	{ "P2 Button 4", BIT_DIGITAL, DrvJoy[1] + BTN_B4,    "p2 fire 4" },

	{ "Reset",       BIT_DIGITAL, &DrvReset,            "reset"     },
	{ "Diagnostic",  BIT_DIGITAL, &DrvService,          "diag"      },
	{ "Dip A",       BIT_DIPSWITCH, &DrvDips,            "dip"       },
};

STDINPUTINFO(Primrage)

static struct BurnDIPInfo PrimrageDIPList[] = {
	{ 0x16, 0xff, 0xff, 0x00, NULL },
	{ 0, 0xfe, 0, 2, "Free Play" },
	{ 0x16, 0x01, 0x01, 0x00, "Off" },
	{ 0x16, 0x01, 0x01, 0x01, "On" },
};

STDDIPINFO(Primrage)

// ROM descriptors share the backend's MAME-compatible inventory. The
// TMS320C31 internal boot ROM may be in the game ZIP or either BIOS ZIP.
enum {
	ProgramRom = 0,
	DspProgramRom = 4,
	DspSoundRom = 5,
	PlayfieldRom = 7,
	AlphaRom = 10,
	ObjectRom = 11,
};

static const rom_file_t DspBios = { "tms32031", "c31boot.bin", 0xbddc2763, 0x4000 };

static const rom_file_t *PrimrageRom(game_id_t game, UINT32 index, UINT32 *type)
{
	const game_profile_t *profile = game_profile(game);
	if (index < DspProgramRom) {
		*type = 1 | BRF_PRG | BRF_ESS;
		return &profile->prog[index - ProgramRom];
	}
	if (index == DspProgramRom) {
		*type = 2 | BRF_PRG | BRF_ESS;
		return &profile->dspboot;
	}
	if (index < PlayfieldRom) {
		*type = 3 | BRF_SND;
		return &profile->dspsnd[index - DspSoundRom];
	}
	if (index < AlphaRom) {
		*type = 4 | BRF_GRA;
		return &profile->tiles[index - PlayfieldRom];
	}
	if (index == AlphaRom) {
		*type = 5 | BRF_GRA;
		return &profile->chars;
	}
	if (index < ObjectRom + (UINT32)profile->rle_count) {
		*type = 6 | BRF_GRA;
		return &profile->rle[index - ObjectRom];
	}
	if (index == ObjectRom + (UINT32)profile->rle_count) {
		*type = 7 | BRF_BIOS | BRF_OPT;
		return &DspBios;
	}
	return NULL;
}

static INT32 AtariGtRomInfo(game_id_t game, struct BurnRomInfo *info, UINT32 index)
{
	UINT32 type;
	const rom_file_t *rom = PrimrageRom(game, index, &type);
	if (!rom) return 1;
	if (info) {
		strcpy(info->szName, rom->name);
		info->nLen = rom->length;
		info->nCrc = rom->crc;
		info->nType = type;
	}
	return 0;
}

static INT32 AtariGtRomName(game_id_t game, char **name, UINT32 index, INT32 aka)
{
	UINT32 type;
	const rom_file_t *rom = PrimrageRom(game, index, &type);
	if (!rom || aka || !name) return 1;
	*name = (char *)rom->name;
	return 0;
}

static INT32 PrimrageRomInfo(struct BurnRomInfo *info, UINT32 index)
{
	return AtariGtRomInfo(GAME_PRIMRAGE, info, index);
}

static INT32 PrimrageRomName(char **name, UINT32 index, INT32 aka)
{
	return AtariGtRomName(GAME_PRIMRAGE, name, index, aka);
}

static INT32 PrimrageoRomInfo(struct BurnRomInfo *info, UINT32 index)
{
	return AtariGtRomInfo(GAME_PRIMRAGEO, info, index);
}

static INT32 PrimrageoRomName(char **name, UINT32 index, INT32 aka)
{
	return AtariGtRomName(GAME_PRIMRAGEO, name, index, aka);
}

static INT32 PrimrageZipName(char **name, UINT32 index)
{
	static char names[][16] = { "primrage", "tms32031", "tms320c31" };
	if (!name || index >= sizeof(names) / sizeof(names[0])) return 1;
	*name = names[index];
	return 0;
}

static INT32 PrimrageoZipName(char **name, UINT32 index)
{
	static char clone[] = "primrageo";
	if (!name) return 1;
	if (index != 0) return PrimrageZipName(name, index - 1);

	*name = clone;
	return 0;
}

static INT32 DrvExit()
{
	gtvid_free();
	free(mach.frame_rgb);
	free(mach.frame_ind);
	machine_state_clear_rom_crc();
	free(mach.rom);
	free(mach.ram);
	free(mach.bank);
	free(mach.colorram);
	free(mach.tiles);
	free(mach.chars);
	free(mach.rle);
	free(cage.ram);
	free(cage.iram);
	free(cage.boot);
	free(cage.srom);
	free(cage.bootint);
	for (UINT32 channel = 0; channel < CAGE_DAC_CHANNELS; channel++) {
		free(cage.dac[channel]);
	}
	memset(&mach, 0, sizeof(mach));
	memset(&cage, 0, sizeof(cage));
	mach_profile = NULL;
	free(DrvState);
	DrvState = NULL;
	DrvStateSize = 0;
	return 0;
}

static bool AllocBoard()
{
	mach.rom = (UINT8 *)calloc(RR_ROM_SIZE, 1);
	mach.ram = (UINT8 *)calloc(RR_RAM_SIZE, 1);
	mach.bank = (UINT8 *)calloc(RR_BANK_SIZE, 1);
	mach.colorram = (UINT16 *)calloc(RR_CR_SIZE / 2, sizeof(UINT16));
	mach.tiles = (UINT8 *)calloc(0x300000, 1);
	mach.chars = (UINT8 *)calloc(0x20000, 1);
	mach.rle = (UINT8 *)calloc(0x2000000, 1);
	mach.frame_ind = (UINT16 *)calloc(GT_WIDTH * GT_HEIGHT, sizeof(UINT16));
	mach.frame_rgb = (UINT32 *)calloc(GT_WIDTH * GT_HEIGHT, sizeof(UINT32));

	cage.ram = (UINT32 *)calloc(RR_DSP_RAM_WORDS, sizeof(UINT32));
	cage.iram = (UINT32 *)calloc(0x800, sizeof(UINT32));
	cage.boot = (UINT32 *)calloc(RR_DSP_BOOT_WORDS, sizeof(UINT32));
	cage.srom = (UINT32 *)calloc(RR_DSP_ROM_WORDS, sizeof(UINT32));
	cage.bootint = (UINT32 *)calloc(0x1000, sizeof(UINT32));
	for (UINT32 channel = 0; channel < CAGE_DAC_CHANNELS; channel++) {
		cage.dac[channel] = (INT16 *)calloc(CAGE_DAC_FIFO, sizeof(INT16));
		if (!cage.dac[channel]) return false;
	}
	return mach.rom && mach.ram && mach.bank && mach.colorram && mach.tiles &&
		mach.chars && mach.rle && mach.frame_ind && mach.frame_rgb &&
		cage.ram && cage.iram && cage.boot && cage.srom && cage.bootint;
}

static bool LoadSoundRoms(UINT8 *scratch)
{
	if (BurnLoadRom(scratch, DspProgramRom, 1)) return false;
	for (UINT32 i = 0; i < RR_DSP_BOOT_WORDS; i++) {
		cage.boot[i] = scratch[i];
	}
	for (UINT32 half = 0; half < 2; half++) {
		if (BurnLoadRom(scratch, DspSoundRom + half, 1)) return false;
		for (UINT32 i = 0; i < 0x100000; i++) {
			const UINT32 word = scratch[i * 2] | ((UINT32)scratch[i * 2 + 1] << 8);
			cage.srom[0x100000 + i] |= word << (16 * half);
		}
	}

	memset(scratch, 0, DspBios.length);
	if (BurnLoadRom(scratch, ObjectRom + mach_profile->rle_count, 1) == 0 &&
		crc32(0, scratch, DspBios.length) == DspBios.crc) {
		for (UINT32 i = 0; i < 0x1000; i++) {
			const UINT8 *bytes = scratch + i * 4;
			cage.bootint[i] = bytes[0] | ((UINT32)bytes[1] << 8) |
				((UINT32)bytes[2] << 16) | ((UINT32)bytes[3] << 24);
		}
	}
	return true;
}

static bool LoadBoardRoms()
{
	for (INT32 lane = 0; lane < 4; lane++) {
		if (BurnLoadRom(mach.rom + lane, ProgramRom + lane, 4)) return false;
	}
	for (INT32 plane = 0; plane < 3; plane++) {
		if (BurnLoadRom(mach.tiles + plane * 0x100000, PlayfieldRom + plane, 1)) return false;
	}
	if (BurnLoadRom(mach.chars, AlphaRom, 1)) return false;

	for (INT32 i = 0; i < mach_profile->rle_count; i += 2) {
		const INT32 offset = (i == 0) ? 0 : 0x800000 + (i / 2 - 1) * 0x200000;
		if (BurnLoadRom(mach.rle + offset + 1, ObjectRom + i, 2)) return false;
		if (BurnLoadRom(mach.rle + offset, ObjectRom + i + 1, 2)) return false;
	}

	UINT8 *scratch = (UINT8 *)BurnMalloc(0x200000);
	if (!scratch) return false;
	const bool loaded = LoadSoundRoms(scratch);
	BurnFree(scratch);
	return loaded;
}

static UINT32 AudioPhase;
static bool AudioPrimed;
static INT16 AudioLeft, AudioRight, AudioNextLeft, AudioNextRight;

static void ResetAudio()
{
	// This queue feeds the host only and is omitted from the machine state.
	// Discard samples from the abandoned timeline before continuing playback.
	for (UINT32 channel = 0; channel < CAGE_DAC_CHANNELS; channel++) {
		cage.dac_rd[channel] = cage.dac_wr[channel];
	}
	AudioPhase = 0;
	AudioPrimed = false;
}

static void ResetBoard()
{
	machine_reset();
	ResetAudio();
}

static INT32 AtariGtInit(game_id_t game)
{
	mach_profile = game_profile(game);
	if (!AllocBoard() || !LoadBoardRoms()) {
		DrvExit();
		return 1;
	}

	gtvid_decode();
	machine_state_size(&DrvStateSize);
	DrvState = (UINT8 *)calloc(DrvStateSize, 1);
	if (!gt_pf || !gt_alpha || !DrvState) {
		DrvExit();
		return 1;
	}

	BurnSetRefreshRate((double)GT_FPS_NUM / GT_FPS_DEN);
	eeprom_factory();
	DrvAppliedFreePlay = -1;
	ResetBoard();
	return 0;
}

static INT32 PrimrageInit()
{
	return AtariGtInit(GAME_PRIMRAGE);
}

static INT32 PrimrageoInit()
{
	return AtariGtInit(GAME_PRIMRAGEO);
}

static bool ApplyFreePlay()
{
	const INT32 requested = DrvDips & 1;
	if (requested == DrvAppliedFreePlay) return false;

	// The original program writes its own EEPROM defaults on first boot.
	// Wait for that record before applying the DIP to the operator settings.
	const INT32 current = adjust_get(ADJ_FREE_PLAY);
	if (current < 0) return false;
	DrvAppliedFreePlay = requested;
	if (current == requested || !adjust_set(ADJ_FREE_PLAY, requested)) return false;

	adjust_apply();
	return true;
}

static void DrawAudio()
{
	if (!pBurnSoundOut || nBurnSoundRate <= 0 || !cage.dac_rate) {
		ResetAudio();
		return;
	}

	const UINT32 step = ((UINT64)cage.dac_rate << 16) / nBurnSoundRate;
	if (!AudioPrimed) {
		cage_mix(&AudioLeft, &AudioRight, 1);
		cage_mix(&AudioNextLeft, &AudioNextRight, 1);
		AudioPrimed = true;
	}
	for (INT32 i = 0; i < nBurnSoundLen; i++) {
		const INT32 weight = AudioPhase;
		pBurnSoundOut[2 * i] = (INT16)(((INT32)AudioLeft * (0x10000 - weight) +
			(INT32)AudioNextLeft * weight) >> 16);
		pBurnSoundOut[2 * i + 1] = (INT16)(((INT32)AudioRight * (0x10000 - weight) +
			(INT32)AudioNextRight * weight) >> 16);
		AudioPhase += step;
		while (AudioPhase >= 0x10000) {
			AudioPhase -= 0x10000;
			AudioLeft = AudioNextLeft;
			AudioRight = AudioNextRight;
			cage_mix(&AudioNextLeft, &AudioNextRight, 1);
		}
	}
}

static INT32 DrvDraw()
{
	if (!pBurnDraw) return 0;
	for (UINT32 y = 0; y < GT_HEIGHT; y++) {
		UINT8 *dst = pBurnDraw + (ptrdiff_t)y * nBurnPitch;
		const UINT32 *src = mach.frame_rgb + y * GT_WIDTH;
		for (UINT32 x = 0; x < GT_WIDTH; x++) {
			const UINT32 color = src[x];
			PutPix(dst, BurnHighCol((color >> 16) & 0xff, (color >> 8) & 0xff, color & 0xff, 0));
			dst += nBurnBpp;
		}
	}
	return 0;
}

static INT32 DrvFrame()
{
	if (ApplyFreePlay() || DrvReset) ResetBoard();

	UINT16 controls[2] = { 0, 0 };
	for (INT32 player = 0; player < 2; player++) {
		for (INT32 button = 0; button < NBUTTONS; button++) {
			controls[player] |= (DrvJoy[player][button] & 1) << button;
		}
	}
	controls_apply(controls, DrvService);
	machine_frame();
	DrawAudio();
	return DrvDraw();
}

static INT32 DrvScan(INT32 action, INT32 *minVersion)
{
	if (minVersion) *minVersion = nBurnVer;

	if (action & ACB_NVRAM) {
		// FBNeo sizes NVRAM and volatile areas independently. Keep this
		// area visible in a full scan as well so the lengths add up.
		struct BurnArea area = { eeprom.data, sizeof(eeprom.data), 0, (char *)"Atari GT EEPROM" };
		if (BurnAcb(&area)) return 1;
	}
	if (action & ACB_DRIVER_DATA) {
		if (!DrvState) return 1;
		if (action & ACB_READ) machine_state_save(DrvState);

		struct BurnArea area = { DrvState, DrvStateSize, 0, (char *)"Atari GT state" };
		if (BurnAcb(&area)) return 1;
		SCAN_VAR(DrvAppliedFreePlay);
		if (action & ACB_WRITE) {
			if (machine_state_load(DrvState, DrvStateSize)) return 1;
			ResetAudio();
		}
	}
	return 0;
}

struct BurnDriver BurnDrvPrimrage = {
	"primrage", NULL, "tms32031", NULL, "1994",
	"Primal Rage (version 2.3, Jan 1995)\0", NULL, "Atari Games", "Atari GT",
	NULL, NULL, NULL, NULL,
	BDF_GAME_WORKING, 2, HARDWARE_MISC_POST90S, GBF_VSFIGHT, 0,
	PrimrageZipName, PrimrageRomInfo, PrimrageRomName, NULL, NULL, NULL, NULL, PrimrageInputInfo, PrimrageDIPInfo,
	PrimrageInit, DrvExit, DrvFrame, DrvDraw, DrvScan, NULL,
	0x8000, GT_WIDTH, GT_HEIGHT, 4, 3
};

// The December board starts a player with an attack button. The backend
// maps the FBNeo Start input to its first attack bit as a convenience.
struct BurnDriver BurnDrvPrimrageo = {
	"primrageo", "primrage", "tms32031", NULL, "1994",
	"Primal Rage (version 2.3, Dec 1994)\0", NULL, "Atari Games", "Atari GT",
	NULL, NULL, NULL, NULL,
	BDF_GAME_WORKING | BDF_CLONE, 2, HARDWARE_MISC_POST90S, GBF_VSFIGHT, 0,
	PrimrageoZipName, PrimrageoRomInfo, PrimrageoRomName, NULL, NULL, NULL, NULL, PrimrageInputInfo, PrimrageDIPInfo,
	PrimrageoInit, DrvExit, DrvFrame, DrvDraw, DrvScan, NULL,
	0x8000, GT_WIDTH, GT_HEIGHT, 4, 3
};
