#include "Tactical/REVENGE_2D1B_INTERNAL.h"
#include "revenge/representation.h"

#include <assert.h>

void LoadTacticalMap(word16 mapNumber);

enum { HEIGHT = 48, MAX_WIDTH = 200, HEADER = 12, ORIGIN = 20 };
static byte mapFile[HEADER + MAX_WIDTH * HEIGHT];
static byte terrain[MAX_WIDTH * HEIGHT];

static word16 Visible(int16 dx, int16 dy)
{
	return TraceMapLineOfSight(ORIGIN, ORIGIN, (int16)(ORIGIN + dx),
		(int16)(ORIGIN + dy), terrain, 1, 2, 3, 16);
}

static void CheckDirection(int16 dx, int16 dy)
{
	/* Seven major steps, with no rounding ties. Place a blocker at each
	 * intermediate coordinate independently, then at the excluded target. */
	assert(Visible(dx, dy));
	for (int step = 1; step <= 7; ++step)
	{
		int x = ORIGIN + (step * dx + (dx < 0 ? -3 : 3)) / 7;
		int y = ORIGIN + (step * dy + (dy < 0 ? -3 : 3)) / 7;
		byte *cell = &terrain[y * MapWidth + x];
		*cell = 3;
		assert(Visible(dx, dy) == (step == 7));
		*cell = 0;
	}
}

int main(void)
{
	static const byte widths[] = {96, 37, 131, 64, 55, 50, 100, 200, 60, 160, 125, 96};
	static const int16 directions[][2] = {
		{0,-7}, {3,-7}, {7,-7}, {7,-3}, {7,0}, {7,3}, {7,7}, {3,7},
		{0,7}, {-3,7}, {-7,7}, {-7,3}, {-7,0}, {-7,-3}, {-7,-7}, {-3,-7}
	};
	static char name[] = "MAP1.MAP";
	CachedFileDescriptor *file = &CachedFileDescriptors[0];
	file->fileName = DosAddress_FromValue(HostFarPointer_Register(name, sizeof(name)));
	file->cachedData = DosAddress_FromValue(HostFarPointer_Register(mapFile, sizeof(mapFile)));
	ResourceFiles.trackedHandles[0] = ORIGINAL_TRACKED_FILE_UNUSED;
	TerrainTypeMap = terrain;
	HostFarPointer_Register(terrain, sizeof(terrain));
	for (size_t i = 0; i < sizeof(widths); ++i)
	{
		mapFile[0] = widths[i];
		mapFile[2] = HEIGHT;
		file->fileLength = HEADER + widths[i] * HEIGHT;
		LoadTacticalMap(1);
		assert(MapWidth == widths[i] && TacticalMapRowWidth == widths[i]);
		assert(file->currentPosition == file->fileLength);
		for (size_t j = 0; j < sizeof(directions) / sizeof(directions[0]); ++j)
			CheckDirection(directions[j][0], directions[j][1]);
	}
	return 0;
}
