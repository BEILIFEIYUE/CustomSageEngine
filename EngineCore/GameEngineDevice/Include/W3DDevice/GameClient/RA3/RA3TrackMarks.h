// RA3TrackMarks.h -- the marks that wheels and tracks leave on the ground.
//
// Each drawn model with a TrackMarks texture has a strip. While it moves, an edge across its way is laid every 10 units; the last one
// goes along with it. An edge fades over its time, and by its place: the newest is not seen yet, the next ones are at full strength,
// the older ones less and less. What stops leaving marks (a ship, a unit on a bridge ...) goes on with edges that are not seen.
// Drawing only: nothing of the game's logic knows of it.

#pragma once

namespace RA3Render
{
struct View;
}

namespace RA3TrackMarks
{
typedef unsigned Id;		///< 0: none

bool on();
/// a strip with this texture (RA3Render::assetTexture); 0 when there are as many as W3DDeviceSettings' MaxTerrainTracks
Id create(unsigned long long texture);
/// where its middle is now, how wide it is, and whether it leaves a mark here
void move(Id id, float x, float y, float width, bool leavesMark);
/// its model is gone: what it left goes on fading
void release(Id id);
void draw(const RA3Render::View &view);
void reset();
}
