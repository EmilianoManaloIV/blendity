// SPDX-License-Identifier: GPL-2.0-or-later
// The Blockout object (ADR 0129, task 0453): the two components' fields and the snapshot the kernel is given.
#include "blockout_sections.h"
#include "blockout_object.h"
#include "blockout_partition.h"
#include "blockout_sphere.h"
#include "blockout_transitions.h"
#include "blockout_piece_stack.h"  // (round 514: a piece's modifier stack)

#include "../core/hash.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <limits>
#include <map>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

namespace bl {

const char *const kBlockoutShapeNames[8] = {"Box", "Cylinder", "Sphere", "Wedge", "Stairs", "Arch", "Outline", "Mesh"};
const char *const kBlockoutOpNames[3] = {"Add", "Subtract", "Intersect"};
const char *const kBlockoutMethodNames[3] = {"Auto", "Exact", "Field"};
const char *const kBlockoutBlendDetailNames[3] = {"Low", "Medium", "High"};
const char *const kBlockoutWallNames[2] = {"Merge with neighbours", "Keep walls"};
const char *const kBlockoutOpeningNames[3] = {"None", "Door", "Window"};
const char *const kBlockoutClassNames[kBlockoutClasses] = {"Floor", "Walls", "Ceiling", "Outside", "Cut", "Solid", "Glass", "Leaf", "Roof"};
const char *const kBlockoutWindowStyleNames[kBlockoutWindowStyles] = {"Opening Only", "Single", "Double", "Arched", "Fixed", "Grid", "Round"};
const char *const kBlockoutDoorStyleNames[kBlockoutDoorStyles] = {"Opening Only", "Single", "Double", "Sliding", "Arched", "Revolving"};
const char *const kBlockoutSideNames[2] = {"Left", "Right"};

int blockout_door_style_from_word(const std::string &word) {
  std::string w;
  for (char c : word) w += (char)std::tolower((unsigned char)c);
  if (w == "opening" || w == "only" || w == "none" || w == "hole" || w == "openingonly") return kDoorOpeningOnly;
  if (w == "single") return kDoorSingle;
  if (w == "double") return kDoorDouble;
  if (w == "sliding" || w == "slide") return kDoorSliding;
  if (w == "arched" || w == "arch") return kDoorArched;
  if (w == "revolving" || w == "revolve" || w == "drum") return kDoorRevolving;
  return -1;
}

const char *const *blockout_style_names(int opening, int &count) {
  count = opening == 1 ? kBlockoutDoorStyles : kBlockoutWindowStyles;
  return opening == 1 ? kBlockoutDoorStyleNames : kBlockoutWindowStyleNames;
}

int blockout_style_from_word(int opening, const std::string &word) {
  return opening == 1 ? blockout_door_style_from_word(word) : opening == 2 ? blockout_window_style_from_word(word) : -1;
}

const char *blockout_style_words(int opening) {
  return opening == 1 ? "opening|single|double|sliding|arched|revolving" : "opening|single|double|arched|fixed|grid|round";
}

int blockout_window_style_from_word(const std::string &word) {
  std::string w;
  for (char c : word) w += (char)std::tolower((unsigned char)c);
  if (w == "opening" || w == "only" || w == "none" || w == "hole" || w == "openingonly") return kWindowOpeningOnly;
  if (w == "single") return kWindowSingle;
  if (w == "double") return kWindowDouble;
  if (w == "arched" || w == "arch") return kWindowArched;
  if (w == "fixed") return kWindowFixed;
  if (w == "grid") return kWindowGrid;
  if (w == "round" || w == "porthole") return kWindowRound;
  return -1;
}

namespace {

const char *const kMaterialFieldNames[kBlockoutClasses] = {"Floor Material", "Walls Material", "Ceiling Material", "Outside Material", "Cut Material", "Solid Material", "Glass Material",
                                                           "Leaf Material", "Roof Material"};
const char *const kMaterialHelp[kBlockoutClasses] = {
    "The material of every room's floor (a .mat from the project; none: the default material). A piece's own Floor Material wins over it.",
    "The material of the inside of every room's walls.",
    "The material of every room's ceiling.",
    "The material of the outer faces of every room's walls, floor and ceiling.",
    "The material of the faces a Subtract piece cut (a door's or window's reveal, a pocket's sides), and of what an Intersect piece trimmed.",
    "The material of a plain Add piece, frame or revolving ring. Piece and face overrides take priority.",
    "The material of a styled window's pane (a thin sheet in its light, when its Glass is on).",
    "The material of a styled door's leaf object (one flat box, or the Wings of a Revolving door): the leaf takes it, not the Blockout's mesh.",
    "The material of the top faces of a Roof preset (the faces that look up; its underside, its gable ends and its eave's edge are Solid)."};

float safe_scale(float v) { return finite_bits(v) && v > 0.0f ? std::min(1000.0f, std::max(0.001f, v)) : 1.0f; }

/* The materials of a Blockout, as its reflect and the baked record's show them. */
void reflect_materials(Reflector &r, std::string *materials, int only_classes_mask, float *scales = nullptr) {
  for (int k = 0; k < kBlockoutClasses; k++) {
    if (!(only_classes_mask & (1 << k))) continue;
    r.asset(kMaterialFieldNames[k], materials[k], ".mat", "Material");
    r.help(kMaterialHelp[k]);
    if (scales) {
      const std::string name = std::string(kBlockoutClassNames[k]) + " Texture Scale";
      r.field(name.c_str(), scales[k], 0.01f, 0.0f, 1000.0f);
      r.help("Metres per tile for this material slot. Zero inherits Texture Scale. Piece and face overrides take priority.");
    }
  }
}

}  // namespace

float Blockout::safe_texture_scale() const { return safe_scale(texture_scale); }

void Blockout::reflect(Reflector &r) {
  r.field("Field Cell", cell, 0.01f, 0.01f, 10.0f);
  r.help("The grid step, in metres, of the field path: every cluster of pieces in a build without Blender's libraries, and the\n"
         "blended ones later. A smaller cell is truer to the pieces and slower.");
  r.enumeration("Method", method, kBlockoutMethodNames, 3);
  r.help("Auto: exact where the build has it (Blender's libraries), else the field path. Exact: the exact boolean only - a build\n"
         "without Blender's libraries builds nothing and the status says why. Field: the field path for every cluster.");
  r.enumeration("Blend Detail", blend_detail, kBlockoutBlendDetailNames, 3);
  r.help("How finely a piece's Blend Radius is meshed: Low a third of the radius, Medium a sixth, High a twelfth (never coarser than Field Cell). "
         "Finer is rounder and slower. A radius below a thirty-second of Field Cell is built unblended and the status says so.");
  r.field("Default Wall Thickness", default_wall, 0.01f, 0.0f, 100.0f);
  r.help("What a new room's Wall, Floor and Ceiling start at, in metres. Rooms already made keep theirs.");
  r.field("Texture Scale", texture_scale, 0.01f, 0.001f, 1000.0f);
  r.help("How many metres a texture tile covers on every face (each face is projected on its own plane - a turned wall and a ramp's slope too): a wall\n"
         "and a floor of different pieces show a texture at one size, its pattern runs on across pieces that meet in a plane, and it stays put when a piece moves.");
  reflect_materials(r, material, (1 << kBlockoutClasses) - 1, class_scale);
  if (r.serializing()) r.field("Slots Set", slots_set);  // (the record that the renderer's materials follow the build, not for hand editing)
}

void BlockoutBaked::reflect(Reflector &r) {
  r.field("Field Cell", cell, 0.01f, 0.01f, 10.0f);
  r.help((std::string("What Unbake gives the Blockout back. The pieces are under the disabled child '") + kBlockoutPiecesName + "'.").c_str());
  r.enumeration("Method", method, kBlockoutMethodNames, 3);
  r.enumeration("Blend Detail", blend_detail, kBlockoutBlendDetailNames, 3);
  r.field("Default Wall Thickness", default_wall, 0.01f, 0.0f, 100.0f);
  r.field("Texture Scale", texture_scale, 0.01f, 0.001f, 1000.0f);
  reflect_materials(r, material, (1 << kBlockoutClasses) - 1, class_scale);
  if (!r.serializing()) return;  // (the records of the bake, not for hand editing)
  r.text("Baked Mesh", mesh_hash);
  r.text("Pieces Id", pieces_id);
  r.field("Slots Set", slots_set);
}

blockout::Settings Blockout::settings() const {
  blockout::Settings s;
  s.cell = finite_bits(cell) ? std::min(10.0f, std::max(0.01f, cell)) : 0.1f;
  s.path = (blockout::Path)std::min(2, std::max(0, method));
  s.blend_detail = std::min(2, std::max(0, blend_detail));
  return s;
}

namespace {

/* Which shapes have an inside to walk in: box, cylinder, sphere, wedge (a sloped ceiling), outline. */
bool shape_can_be_room(int shape) { return shape == 0 || shape == 1 || shape == 2 || shape == 3 || shape == 6; }

}  // namespace

/* A window's Style and the numbers its style reads (round 498): the rows another style does not use stay out of the Inspector. */
static void reflect_window_rows(Reflector &r, BlockoutPiece &p, bool all, int st) {
  if (!all && st == kWindowOpeningOnly) return;
  r.field("Frame Width", p.frame_width, 0.005f, kBlockoutMinSize, 1000.0f);
  r.help("The frame's width round the light, in metres; glazing bars are half of it, a Double's mullion all of it. The frame and the bars take at most seven tenths of the width and of the height, so a light is always left.");
  r.field("Frame Depth", p.frame_depth, 0.005f, kBlockoutMinSize, 1000.0f);
  r.help("How deep the frame (and the pane inside it) stands, centred in the window's Depth; at most the Depth.");
  if (all || st == kWindowGrid) {
    r.field("Panes Across", p.panes_across, 1, 12);
    r.help("Lights side by side, divided by vertical glazing bars (1 to 12).");
    r.field("Panes Up", p.panes_up, 1, 12);
    r.help("Lights one above the other, divided by horizontal glazing bars (1 to 12).");
  }
  if (all || st == kWindowArched) {
    r.field("Arch Rise", p.arch_rise, 0.01f, 0.0f, 1000.0f);
    r.help("How high the round head rises above the line it springs from, in metres: 0 is a half circle (half the Width). The head ends at the window's Head.");
  }
  r.field("Glass", p.glass);
  r.help("A thin pane (thinner than the frame) closes the light. Off: an open light.");
  if (all || (st != kWindowFixed && st != kWindowRound)) {
    r.field("Sill Board", p.sill_board);
    r.help("A board under the window that stands out past the wall on both faces. (Fixed and Round windows have none.)");
    r.field("Sill Overhang", p.sill_overhang, 0.005f, 0.0f, 1000.0f);
    r.help("How far the sill board reaches past the opening's sides and past the wall's two faces, in metres (0: flush with them).");
  }
}

/* A styled door's rows (round 499): only those the style reads. Frame Width, Frame Depth and Arch Rise are the window's rows, shared. */
static void reflect_door_rows(Reflector &r, BlockoutPiece &p, bool all, int st) {
  if (!all && st == kDoorOpeningOnly) return;
  const bool revolving = st == kDoorRevolving;
  if (all || !revolving) {
    r.field("Frame Width", p.frame_width, 0.005f, kBlockoutMinSize, 1000.0f);
    r.help("The frame's width round the opening (the two jambs and the head; there is no sill), in metres. It takes at most seven tenths of the width and of the height, so an opening is always left.");
    r.field("Frame Depth", p.frame_depth, 0.005f, kBlockoutMinSize, 1000.0f);
    r.help("How deep the frame (and a swung leaf's hinge) stands, centred in the door's Depth; at most the Depth.");
  }
  if (all || st == kDoorArched) {
    r.field("Arch Rise", p.arch_rise, 0.01f, 0.0f, 1000.0f);
    r.help("How high the round head rises above the line it springs from, in metres: 0 is a half circle (half the Width). The head ends at the door's Head. An Arched door's leaf is square: it stands up to the line the round head springs from, and the round head above it stays open.");
  }
  /* (Round 515: the leaf is an object under the door. For a Revolving door the Leaf row is its wings, `wings` - off by default: the drum alone is the blocked-out space.) */
  if (all || !revolving) {
    r.field("Leaf", p.leaf);
    r.help("The door's leaf: its own object under the door (an object with a mesh, pivot at the hinge) that Open Amount - or the Rotate tool - swings without rebuilding the wall. Off: no leaf object, an open doorway. The doorway is in the Blockout's mesh and the frame is an object of its own under the door, whatever the Leaf says; a closed leaf is not part of the lightmap bake.");
  }
  if (!all && revolving) {
    r.field("Leaf", p.wings);
    r.help("The Wings: four vanes in a cross, one object under the door, turning about the drum's axis with Open Amount (1 is a quarter turn). Off (the default): the drum is only the blocked-out space of a revolving door.");
  }
  if (all || p.leaf_on()) {
    r.field("Leaf Thickness", p.leaf_thickness, 0.005f, kBlockoutMinSize, 1000.0f);
    r.help("How thick the leaf (or each vane) is, through the wall, in metres. A leaf that swings in the frame is held to six tenths of the Frame Depth; a Sliding leaf on the wall's face may be as thick as you like.");
  }
  if (all || p.leaf_on()) {
    r.field("Open Amount", p.open_amount, 0.01f, 0.0f, 1.0f);
    r.help("0 closed to 1 open: a Single, Double or Arched leaf swings that fraction of 90 degrees about its hinge, into the room the door faces (its +Z side); a Sliding leaf slides that fraction of its own width along the wall; the Wings turn that fraction of a quarter turn. "
           "Only the leaf object moves - the Blockout's mesh is not built again, and nothing in front of the wall is cut. Turning a leaf with the Rotate tool writes the angle back here.");
  }
  if (all || ((st == kDoorSingle || st == kDoorArched) && p.leaf)) {
    r.enumeration("Hinge Side", p.hinge_side, kBlockoutSideNames, 2);
    r.help("Which jamb a Single (or Arched) leaf hangs on. Left: the hinge is on your left when you stand in the room the door opens into, facing the door (its +X side); Right is the other jamb. (A Double hangs one on each.)");
  }
  if (all || (st == kDoorSliding && p.leaf)) {
    r.enumeration("Slide Direction", p.slide_direction, kBlockoutSideNames, 2);
    r.help("Which way a Sliding leaf slides along the wall as Open Amount grows. Left: toward your left when you stand in the room the door opens into, facing the door (its +X side); Right is the other way.");
  }
  if (all || revolving) {
    r.field("Drum Radius", p.drum_radius, 0.01f, kBlockoutMinSize, 1000.0f);
    r.help("A Revolving door is the blocked-out space: a round drum of this radius cut through the wall, and a ring one wall-thickness thick round it that stands out of both faces of the wall. Its Wings (Leaf on) are a separate object inside the drum.");
  }
}

/* A window's or door's Style and the numbers its style reads (round 498; doors round 499): the rows another style does not use stay out of the Inspector. The Style
 * is one number, so a file keeps it once (`all`: the window's words, the widest range - a load holds it to what it is). */
static void reflect_opening_style(Reflector &r, BlockoutPiece &p, bool all) {
  const bool door = p.opening == 1 && !all;
  if (door) {
    r.enumeration("Style", p.style, kBlockoutDoorStyleNames, kBlockoutDoorStyles);
    r.help("What the door adds to the wall besides the hole. Opening Only: nothing (a plain cut). Single: a frame and one leaf hinged at one jamb. Double: a leaf on each jamb. "
           "Sliding: a leaf on the wall's face that slides along it. Arched: a Single with a round head (its square leaf stands up to where the head springs). Revolving: the blocked-out space - a round drum "
           "cut through the wall and a ring round it (Width is the two entries through the ring, at most eight tenths of the drum's width). A style brings its own size when it is chosen "
           "(Double 1.8 m wide: two 0.9 m leaves; Revolving 1.2 m) when the Width and Head are still the old style's; a size you set stays. The Frame object (and a Revolving door's ring) takes the Solid material, the leaf the Leaf material, the hole's reveal the Cut material. The frame and the leaf are objects under the door: they take modifiers.");
    reflect_door_rows(r, p, false, std::min(kBlockoutDoorStyles - 1, std::max(0, p.style)));
    return;
  }
  r.enumeration("Style", p.style, kBlockoutWindowStyleNames, kBlockoutWindowStyles);
  r.help("What the window adds to the wall besides the hole. Opening Only: nothing (a plain cut). Single: a frame, a pane and a sill board. Double: two lights "
         "with a mullion (1.5 m wide against the others' 1.2 m: choosing a style gives its size while the Width and Head are still the old style's, a size you set stays; a Round window keeps its size when you switch away). Arched: a round head. Fixed: a frame and one pane, no sill board. Grid: Panes Across x Panes Up with glazing bars. Round: a porthole - a circle "
         "when it is made (Head = Sill + Width); change Width or Head afterwards and it is an ellipse. "
         "The Frame object (frame, bars and sill board) takes the Solid material, the Glass object the Glass material, the hole's reveal the Cut material. The frame and the glass are objects under the window: they take modifiers.");
  reflect_window_rows(r, p, all, std::min(kBlockoutWindowStyles - 1, std::max(0, p.style)));
  if (all) {  // (the door's own numbers: one row each, the window's shared ones above)
    r.field("Leaf", p.leaf);
    r.field("Wings", p.wings);  // (round 515: a Revolving door's Leaf row; a file of round 499 has none and loads with the drum alone)
    r.field("Leaf Thickness", p.leaf_thickness, 0.005f, kBlockoutMinSize, 1000.0f);
    r.field("Open Amount", p.open_amount, 0.01f, 0.0f, 1.0f);
    r.enumeration("Hinge Side", p.hinge_side, kBlockoutSideNames, 2);
    r.enumeration("Slide Direction", p.slide_direction, kBlockoutSideNames, 2);
    r.field("Drum Radius", p.drum_radius, 0.01f, kBlockoutMinSize, 1000.0f);
  }
}

/* A preset's own numbers (round 500): only the rows of the preset in use (`all`: every row, for the file). Radius, Height, Segments, Steps, Fill Under, Inner Radius, Size, Depth and the
 * outline are the shapes' rows, shown by BlockoutPiece::reflect for the presets that read them. Ridge Height is not a stored number: it is worked out from Pitch (and sets it). */
static void reflect_preset_rows(Reflector &r, BlockoutPiece &p, bool all) {
  const int k = p.preset;
  const bool column = k == kPresetColumn || k == kPresetPilaster, stairs = k == kPresetStairsL || k == kPresetStairsU;
  if (all || k == kPresetColumn) {
    r.field("Square Shaft", p.square);
    r.help("A square shaft instead of a round one (a Pilaster's is always square).");
  }
  if (all || column) {
    r.field("Base Height", p.base_height, 0.01f, 0.0f, 10000.0f);
    r.help("The plinth under the shaft, in metres (0: none). A plinth and a capital together take at most nine tenths of the height.");
    r.field("Capital Height", p.capital_height, 0.01f, 0.0f, 10000.0f);
    r.help("The block on top of the shaft, in metres (0: none).");
    r.field("Base Width", p.base_width, 0.01f, kBlockoutMinSize, 10000.0f);
    r.help("How wide the plinth is across (a square block; never narrower than the shaft). A Pilaster's stands out half as far as it is wide.");
    r.field("Capital Width", p.capital_width, 0.01f, kBlockoutMinSize, 10000.0f);
    r.help("How wide the capital is across (never narrower than the shaft).");
    r.field("Taper", p.taper, 0.01f, 0.05f, 2.0f);
    r.help("The shaft's width at its top as a share of its width at the bottom: 1 is straight, 0.8 narrows by a fifth. Held to 0.05 .. 2.");
  }
  if (!all && (k == kPresetPortico || k == kPresetPergola)) {
    // The file already stores these fields for the railing, roof and arcade.
    r.field("Length", p.length, 0.01f, kBlockoutMinSize, 200.0f);
    r.help("Outside length along X.");
    r.field("Post Size", p.post_size, 0.005f, kBlockoutMinSize, 200.0f);
    r.help("Side of each square post. Leave space between neighbouring posts.");
    r.field("Thickness", p.thickness, 0.01f, kBlockoutMinSize, 200.0f);
    r.help(k == kPresetPortico ? "Thickness of the continuous roof." : "Beam depth and square rafter size.");
    r.field("Count", p.count, 2, 64);
    r.help(k == kPresetPortico ? "Posts in each row." : "Rafters across the two beams.");
  }
  if (all || k == kPresetRailing || k == kPresetRoof || stairs) {
    r.field("Length", p.length, 0.01f, kBlockoutMinSize, 10000.0f);
    r.help(k == kPresetRailing ? "The run of the railing along X, in metres, when it has no outline (with one, it runs along each side of the outline)."
           : k == kPresetRoof  ? "The roof's length along X - the way the ridge runs - not counting the overhang."
                               : stairs ? "Lower run along Z. The upper flight follows it when Second Run is zero." : "How long each flight runs, in metres.");
  }
  if (all || k == kPresetRailing) {
    r.field("Post Spacing", p.post_spacing, 0.01f, kBlockoutMinSize, 10000.0f);
    r.help("The most the posts stand apart: they stand at both ends and evenly between, so 5 m at 1 m is 6 posts (at most 256 a side, 1024 a railing).");
    r.field("Post Size", p.post_size, 0.005f, kBlockoutMinSize, 10000.0f);
    r.help("A post's width, square.");
    r.field("Rail Height", p.rail_height, 0.01f, kBlockoutMinSize, 10000.0f);
    r.help("The top of the top rail above the piece's origin.");
    r.field("Rail Size", p.rail_size, 0.005f, kBlockoutMinSize, 10000.0f);
    r.help("The rails' thickness, square.");
    r.field("Bottom Rail", p.bottom_rail);
    r.help("A second rail low between the posts.");
  }
  if (all || k == kPresetRoof) {
    r.enumeration("Roof Style", p.roof_style, kBlockoutRoofStyleNames, kBlockoutRoofStyles);
    r.help("Gable: two slopes meeting at a ridge along X. Hip: four slopes. Shed: one slope rising towards +Z. Over an outline with square corners the roof is the union of one roof over each of its rectangles.");
    r.field("Pitch", p.pitch, 0.5f, 0.0f, 85.0f);
    r.help("The slope in degrees (0 to 85). Ridge Height is worked out from it, and setting Ridge Height sets it.");
    if (!r.serializing()) {
      float ridge = blockout_roof_ridge(p);
      const float before = ridge;
      r.field("Ridge Height", ridge, 0.01f, 0.0f, 10000.0f);
      r.help("How high the roof rises over its base: the Pitch's tangent times the half span (a Hip: the nearer half side; a Shed: the whole span). Setting it sets Pitch.");
      if (ridge != before) blockout_roof_set_ridge(p, ridge);
    }
    r.field("Overhang", p.overhang, 0.01f, 0.0f, 10000.0f);
    r.help("How far the roof's base reaches past the Length and the Span on every side; the pitch starts at its edge.");
    r.field("Thickness", p.thickness, 0.01f, 0.0f, 10000.0f);
    r.help("The roof sheet's thickness, measured straight down. 0: a solid roof.");
  }
  if (all || k == kPresetRoof || k == kPresetArcade) {
    r.field("Span", p.span, 0.01f, kBlockoutMinSize, 10000.0f);
    r.help(k == kPresetRoof ? "The roof's span across (Z), not counting the overhang." : "The clear width of one arch, between two columns.");
  }
  if (all || stairs || k == kPresetSpiral) {
    r.field("Total Height", p.total_height, 0.01f, kBlockoutMinSize, 10000.0f);
    r.help("The height the last step's tread reaches. Stairs L and U climb half of it in each flight, with the landing at the middle.");
  }
  if (all || stairs) {
    r.field("Flight Width", p.stair_width, 0.01f, kBlockoutMinSize, 10000.0f);
    r.help("The width of the flights and the landing.");
  }
  if (all || stairs) {
    r.field("Second Run", p.second_run, 0.01f, 0.0f, 200.0f);
    r.help("Upper flight length. Zero follows Length. Drag either run to separate the two.");
    r.field("Landing Extra", p.landing_extra, 0.01f, 0.0f, 200.0f);
    r.help(k == kPresetStairsU ? "Extra depth beyond the two flights, along local Z." : "Extra distance along the turn before the upper flight starts. Zero gives a square landing.");
    r.field("Turn Left", p.turn_left);
    r.help("Turn toward local -X instead of +X.");
  }
  if (all || k == kPresetSpiral) {
    r.field("Turn", p.turn, 1.0f, -1440.0f, 1440.0f);
    r.help("How far the steps turn round the post, in degrees (negative: the other way; at most 170 degrees a step).");
  }
  if (all || k == kPresetArcade) {
    r.field("Count", p.count, 1, 256);
    r.help("How many arches: they stand on Count + 1 columns.");
    r.field("Column Width", p.column_width, 0.01f, kBlockoutMinSize, 10000.0f);
    r.help("The width of a column along X.");
    r.field("Arch Thickness", p.arch_thickness, 0.01f, kBlockoutMinSize, 10000.0f);
    r.help("How wide the arch's ring is at its springing (at most the column's width).");
    if (!all) {  // (the window's and door's Arch Rise is the same number: the file has it once)
      r.field("Arch Rise", p.arch_rise, 0.01f, 0.0f, 10000.0f);
      r.help("How high the arch rises above its springing line: 0 is a half circle (half the Span).");
    }
  }
}

bool BlockoutPiece::is_room() const { return room && opening == 0 && shape_can_be_room(shape) && !is_preset(); }

bool blockout_surface_side(uint32_t side) {
  return side < blockout::kSideRoomClass && side != blockout::kSideInner;
}

namespace {
constexpr int max_face_surfaces = 4096;
float local_scale(float v) { return finite_bits(v) && v > 0.0f ? safe_scale(v) : 0.0f; }
float seam_width(float v, float fallback) { return finite_bits(v) && v >= 0.0f ? std::min(v,100.0f) : fallback; }
template<class T> auto side_at(T &list, uint32_t side) {
  return std::lower_bound(list.begin(), list.end(), side,
                          [](const BlockoutFaceSurface &a, uint32_t b) { return a.side < b; });
}
}  // namespace

const BlockoutFaceSurface *BlockoutPiece::face_surface(uint32_t side) const {
  auto it = side_at(face_surfaces, side);
  return it != face_surfaces.end() && it->side == side ? &*it : nullptr;
}

bool BlockoutPiece::set_face_surface(uint32_t side, const std::string &path, float scale, float width) {
  if (!blockout_surface_side(side) || !finite_bits(scale) || scale < 0 || !finite_bits(width) || width < -1) return false;
  scale = local_scale(scale);
  width = seam_width(width, -1.0f);
  auto it = side_at(face_surfaces, side);
  const bool found = it != face_surfaces.end() && it->side == side;
  if (path.empty() && !scale && width < 0) {
    if (!found) return false;
    face_surfaces.erase(it);
  } else if (found) {
    if (it->material == path && it->scale == scale && it->blend == width) return false;
    *it = {side, path, scale, width};
  } else {
    if (face_surfaces.size() >= max_face_surfaces) return false;
    face_surfaces.insert(it, BlockoutFaceSurface{side,path,scale,width});
  }
  return true;
}

namespace {
void reflect_face_surfaces(Reflector &r, BlockoutPiece &p) {
  int count = (int)p.face_surfaces.size();
  r.field("Face Surface Count", count, 0, max_face_surfaces);
  if (count < 0 || count > max_face_surfaces) return;
  const bool resized = (size_t)count != p.face_surfaces.size();
  bool changed = resized;
  std::vector<BlockoutFaceSurface> restored;
  for (int i = 0; i < count; ++i) {
    auto entry = resized ? BlockoutFaceSurface{} : p.face_surfaces[(size_t)i];
    int side = resized ? -1 : (int)entry.side;
    const std::string key = "Face Surface " + std::to_string(i);
    r.field((key+" Side").c_str(), side);
    r.asset((key+" Material").c_str(), entry.material, ".mat", "Material");
    r.field((key+" Scale").c_str(), entry.scale);
    r.field((key+" Blend").c_str(), entry.blend);
    // A reader may replace values without changing the number of assignments.
    // Stage replacement so a changed side never reorders an unread entry.
    entry.side = (uint32_t)side;
    if (!changed) {
      const auto &old = p.face_surfaces[(size_t)i];
      if (old.side == entry.side && old.material == entry.material && old.scale == entry.scale && old.blend == entry.blend) continue;
      restored.assign(p.face_surfaces.begin(),p.face_surfaces.begin()+i);
      changed = true;
    }
    if (side >= 0) restored.push_back(std::move(entry));
  }
  if (changed) {
    p.face_surfaces.clear();
    for (const auto &entry : restored) p.set_face_surface(entry.side,entry.material,entry.scale,entry.blend);
  }
}

// Keep matching segments after an outline edit. An inserted point splits its old wall in two.
void remap_outline_sides(BlockoutPiece &p, const std::vector<Vec2> &before) {
  if (p.face_surfaces.empty() || p.outline.size() < 3 || before.size() < 3) return;
  auto index = [&](Vec2 v) {
    for (size_t i = 0; i < before.size(); ++i)
      if (before[i].x == v.x && before[i].y == v.y) return (int)i;
    return -1;
  };
  auto old = std::move(p.face_surfaces);
  p.face_surfaces.clear();
  for (uint32_t base : {0u,blockout::kSideShell}) {
    auto copy = [&](uint32_t from, uint32_t to) {
      auto it = side_at(old, base+from);
      if (it != old.end() && it->side == base+from) p.set_face_surface(base+to,it->material,it->scale,it->blend);
    };
    copy(0,0);
    copy(1,1);
    for (size_t i = 0; i < p.outline.size(); ++i) {
      int a = index(p.outline[i]), b = index(p.outline[(i+1)%p.outline.size()]);
      if (a < 0 && b >= 0) a = (b+(int)before.size()-1)%(int)before.size();
      if (a >= 0 && b >= 0 && (b+1)%(int)before.size() == a) a = b;
      if (a >= 0) copy(2+(uint32_t)a,2+(uint32_t)i);
    }
  }
}
}  // namespace

void BlockoutPiece::reflect(Reflector &r) {
  if (r.all_fields()) r.text("Cut Sections", cut_sections);
  const bool all = r.all_fields();
  const int k = std::min(7, std::max(0, shape));
  const bool is_opening = opening != 0, is_room = this->is_room();
  const bool room_shape = shape_can_be_room(k);
  const bool pre = is_preset();  // (round 500: a preset's rows - its own numbers and the shared ones it reads - replace the shape's)
  const int pk = pre ? preset : 0;
  const auto preset_is = [&](std::initializer_list<int> kinds) { for (int v : kinds) if (pk == v) return true; return false; };
  if (all || !is_opening) {
    r.enumeration("Preset", preset, kBlockoutPresetNames, kBlockoutPresets);
    r.help("An architectural piece that is one object whose numbers make its solids: a Column, Pilaster, Beam, Railing, Roof, Stairs with a landing (L or U), Spiral Stairs, Arcade, Portico or Pergola. None: an ordinary shape. "
           "Changing it keeps the numbers the new preset shares with the old one (Radius, Height, Steps ...): the other rows start at what they were.");
  }
  if (all || (!is_opening && !pre)) {  // (an opening is a box that cuts: its shape and operation are not its to choose)
    r.enumeration("Shape", shape, kBlockoutShapeNames, 8);
    r.help("What the piece is: a box, a cylinder (up Y) or a sphere centred on the object; a wedge (a ramp: tall at -Z, sloping down to +Z), "
           "stairs (climbing towards +Z), an arch (standing in the XY plane), an outline (corners in the XZ plane, pulled up) or any mesh of the "
           "scene. A room's shape is its air.");
    r.greyed(is_room);
    r.enumeration("Operation", operation, kBlockoutOpNames, 3);
    r.help(is_room ? "A room's Operation is ignored: a room is its walls with its air cut out (Walls says whether they merge with its neighbours')."
                   : "Add joins the piece to the Blockout's mesh; Subtract cuts it out of everything added (a door, a window, a pocket); "
                     "Intersect keeps only what is inside it (two of them: what is inside both).");
    r.greyed(false);
    if (all || room_shape) {  // (stairs, an arch and a mesh have no inside to walk in)
      r.field("Room", room);
      r.help("A room: the shape is the air you walk in, and the piece brings its own walls, floor and ceiling. Rooms that overlap become one "
             "space, the wall between them gone where their air overlaps. A wedge's room has a sloped ceiling; an outline's walls are as thick "
             "all the way round.");
    }
  }
  if (all || is_room) {
    r.field("Wall", wall, 0.01f, 0.0f, 1000.0f);
    r.help("The wall's thickness, in metres in the Blockout's space, measured square to the room's own sides whatever the room's scale (up to "
           "1000 m; a cylinder's wall is measured at its facets' middles, and an elliptical cylinder's varies between its two axes). 0 on all three "
           "makes a room with no matter of its own: it only clears the rooms it overlaps.");
    r.field("Floor", floor, 0.01f, 0.0f, 1000.0f);
    r.help("The floor's thickness, below the air (metres).");
    r.field("Ceiling", ceiling, 0.01f, 0.0f, 1000.0f);
    r.help("The ceiling's thickness, above the air (metres). Open Top leaves it out.");
    r.enumeration("Walls", walls, kBlockoutWallNames, 2);
    r.help("Merge with neighbours: every room's air clears this room's walls, so rooms that overlap are one space. Keep walls: only this "
           "room's own air clears its walls - it keeps all of them inside another room.");
    r.field("Open Top", open_top);
    r.help(k == 2 ? "Open the top of the sphere. On an inverted hemisphere this removes the ceiling slab."
                  : "No ceiling: the walls end flat at the air's top.");
  }
  if (all || (!is_room && !pre)) {
    r.enumeration("Opening", opening, kBlockoutOpeningNames, 3);
    r.help("A door or a window: a box that cuts through the wall it stands in, sized by Width, Head and Sill. None: an ordinary piece.");
  }
  if (!all && preset_is({kPresetArcade, kPresetPortico, kPresetPergola})) {
    r.field("Depth", depth, 0.01f, kBlockoutMinSize, 1000.0f);
    r.help(pk != kPresetArcade ? "Outside depth along Z." : "How deep the arcade is, along Z: the columns' and the arches' depth.");
  }
  if (all || is_opening) {
    r.field("Width", width, 0.01f, 0.0f, 1000.0f);
    r.help("Across the opening, in metres before the object's own scale.");
    r.field("Head", head, 0.01f, 0.0f, 1000.0f);
    r.help("The top of the opening above the floor line the piece stands on.");
    r.field("Sill", sill, 0.01f, 0.0f, 1000.0f);
    r.help("The bottom of the opening above the floor line: 0 for a door, about 0.9 m for a window.");
    r.field("Depth", depth, 0.01f, 0.0f, 1000.0f);
    r.help("Through the wall: the wall it was put in plus 0.1 m either side, so it always goes through (Depth = the wall's thickness + 0.2 m). A window's sill board reaches out from the wall's face, 0.1 m in from each end of the Depth, and Scale grows the wall part only.");
  }
  if (all || opening == 1 || opening == 2) reflect_opening_style(r, *this, all);
  if (all || pre) reflect_preset_rows(r, *this, all);
  const bool shaped = all || !is_opening;
  if (shaped && (all || (!pre && (k == 0 || k == 3 || k == 4)) || pk == kPresetBeam)) {
    r.field("Size", size);
    r.help(pk == kPresetBeam ? "A beam's Length along X, Depth (how tall it stands, up from the piece's origin) and Width across (Z), before the object's own scale."
         : k == 3 ? "Width (X), height (Y) at the tall end and length (Z) of the ramp, before the object's own scale."
                  : k == 4 ? "Width (X), height (Y) and length (Z) of the flight, before the object's own scale."
                           : "Width (X), height (Y) and depth (Z), before the object's own scale.");
  }
  if (shaped && (all || (!pre && (k == 1 || k == 2 || k == 5)) || preset_is({kPresetColumn, kPresetPilaster, kPresetSpiral}))) {
    r.field("Radius", radius, 0.01f, 0.0001f, 10000.0f);
    if (pre) r.help(pk == kPresetSpiral ? "The steps' outer radius." : "The shaft's half-width at the bottom of the shaft (a round shaft's radius, a square one's half side).");
    else if (k == 5) r.help("The arch's outer radius.");
  }
  if (shaped && (all || (!pre && (k == 1 || k == 5 || k == 6)) || preset_is({kPresetColumn, kPresetPilaster, kPresetArcade, kPresetPortico, kPresetPergola}))) {
    r.field("Height", height, 0.01f, 0.0001f, 10000.0f);
    if (pre) r.help(preset_is({kPresetPortico, kPresetPergola}) ? "Overall canopy height from the ground." : pk == kPresetArcade ? "How tall the columns are, up to where the arches spring." : "The whole height of the column, plinth and capital included.");
    else if (k == 5) r.help("How deep the arch is, along Z.");
    else if (k == 6) r.help("How far the outline is pulled up, along Y.");
  }
  if (shaped && (all || (!pre && (k == 1 || k == 2 || k == 5)) || preset_is({kPresetColumn, kPresetArcade}))) {
    r.field("Segments", segments, 3, 256);
    r.help(pre ? "Sides of a round shaft (a tapered one has at most 32); an arcade's arches are cut into half as many blocks." : k == 1 ? "Sides of the cylinder." : k == 5 ? "Blocks the arch is cut into (at least one for each quarter turn it spans)." : "Segments round the sphere.");
  }
  if (shaped && (all || k == 2)) {
    r.field("Rings", rings, 2, 128);
    r.help("Rings along the sphere's curved surface.");
    r.field("Sphere Height", sphere_height, 0.01f, 0.0f, 10000.0f);
    r.help("Height of the retained section in metres. Zero keeps the natural curvature for the radius and cut.");
    r.field("Cut Angle", sphere_cut, 0.5f, 1.0f, 180.0f);
    r.help("Degrees from the pole to the rim. Use 90 for a hemisphere or 180 for a full sphere.");
    r.field("Inverted", sphere_inverted);
    r.help("Point the pole down to make a bowl. Rotate the piece to aim it in another direction.");
    if (all || is_room) {
      r.field("Open Rim", sphere_open_rim);
      r.help("Omit the flat slab at the cut. Otherwise Floor sets its thickness, or Ceiling when inverted.");
      r.field("Pole Opening", sphere_opening, 0.5f, 0.0f, 179.0f);
      r.help("Degrees to remove at the pole. The opening stops one degree before the cut.");
    }
  }
  if (shaped && (all || (!pre && k == 4) || preset_is({kPresetStairsL, kPresetStairsU, kPresetSpiral}))) {
    r.field("Steps", steps, 1, 256);
    r.help(pre ? "How many steps each flight (or the whole spiral) climbs in: 1 to 256." : "How many steps the flight climbs in.");
    r.field("Fill Under", fill_under);
    r.help(pre ? "On: the steps (and the mass a second flight stands on) go down to the ground. Off: a slab under the treads." : "On: each step stands on the ground. Off: a flight with a slab under its treads.");
  }
  if (shaped && (all || (!pre && k == 5) || pk == kPresetSpiral)) {
    r.field("Inner Radius", inner_radius, 0.01f, 0.0f, 10000.0f);
    r.help(pre ? "The post in the middle of the steps." : "The inside of the arch; it has to be less than the outer radius.");
  }
  if (shaped && (all || (!pre && k == 5))) {
    r.field("Angle", angle, 1.0f, 0.0f, 360.0f);
    r.help("How much of a circle the arch spans, in degrees: 180 a half circle, 360 a full ring.");
  }
  if (shaped && (all || (!pre && k == 6) || preset_is({kPresetRailing, kPresetRoof}))) {
    std::string text = blockout_outline_text(outline);
    const std::string before = text;
    r.text("Outline", text);
    r.help("The corners as 'x z; x z; ...' in the piece's XZ plane (3 to 256, either way round, not crossing itself). Drag the points in the Scene "
           "view, or click the + between two to add one.");
    if (text != before) {
      const auto old = outline;
      if (blockout_outline_from_text(text, outline) && !all && !pre && old.size() != outline.size())
        remap_outline_sides(*this,old);
    }
  }
  if (shaped && (all || (!pre && k == 7))) {
    r.object("Mesh Object", mesh_object, "MeshFilter");
    r.help("The object whose mesh is this piece (a closed mesh; an open one is skipped on the exact path). The piece is placed by its own "
           "transform; the object itself is no longer drawn, collided with, baked or exported while the piece is on.");
  }
  if (all || takes_blend()) {
    r.field("Blend Radius", blend, 0.01f, 0.0f, 100.0f);
    r.help("Melts the piece into what it touches, in metres in the Blockout's space: an Add piece gets a rounded fillet along the join, a "
           "Subtract piece a rounded rim. 0: a crisp join. What the blend does not reach stays as it was. Blend Detail on the Blockout sets how "
           "finely the rounded part is meshed. Rooms and Intersect pieces are not blended.");
  }
  /* Round 482: its own materials for the classes of face it makes, and where its faces' texture starts. */
  int shown = 0;
  for (int k = 0; k < kBlockoutClasses; k++) shown |= (all || has_class(k)) << k;
  reflect_materials(r, material, shown);
  r.field("Piece Texture Scale", texture_scale, 0.01f, 0.0f, 1000.0f);
  r.help("Metres per tile. Zero uses the Blockout scale.");
  for (int cls = 0; cls < kBlockoutClasses; ++cls) if (shown & (1 << cls)) {
    const std::string name = std::string(kBlockoutClassNames[cls])+" Texture Scale";
    r.field(name.c_str(), class_scale[cls], 0.01f, 0.0f, 1000.0f);
    r.help("Metres per tile for this component. Zero uses the piece scale.");
  }
  r.field("Piece Material Blend", material_blend, 0.01f, 0.0f, 100.0f);
  r.help("Material transition width in metres. Zero keeps a hard edge. Geometry stays in place.");
  if (r.serializing()) reflect_face_surfaces(r,*this);
  r.field("Texture Offset U", texture_offset_u, 0.01f, -1000.0f, 1000.0f);
  r.help("Shifts the texture on this piece's faces along U, in tiles.");
  r.field("Texture Offset V", texture_offset_v, 0.01f, -1000.0f, 1000.0f);
  r.help("Shifts the texture on this piece's faces along V, in tiles.");
  r.field("Texture Rotation", texture_rotation, 1.0f, -360.0f, 360.0f);
  r.help("Turns the texture on this piece's faces, in degrees about the origin of the projection.");
}

bool BlockoutPiece::has_class(int cls) const {
  if (is_preset()) return cls == kClassSolid || (preset == kPresetRoof && cls == kClassRoof);
  if (is_room()) return cls <= kClassOutside;
  if (is_styled_window()) return cls == kClassCut || cls == kClassSolid || (cls == kClassGlass && glass);  // (round 498: the hole's reveal, the frame, the pane)
  if (is_styled_door()) return cls == kClassCut || cls == kClassSolid || (cls == kClassLeaf && leaf_on());  // (round 499: the reveal, the frame or ring, the leaf - round 515: an object of its own, which takes this piece's Leaf material)
  const bool adds = opening == 0 && operation == (int)blockout::Op::Add;
  return cls == (adds ? kClassSolid : kClassCut);
}

bool BlockoutPiece::takes_blend() const {
  return opening == 0 && !is_preset() && !is_room() && operation != (int)blockout::Op::Intersect && (shape == 0 || shape == 1 || shape == 2);
}

namespace {

float safe_len(float v) { return finite_bits(v) ? std::min(1e6f, std::fabs(v)) : v; }
float safe_thickness(float v) { return finite_bits(v) ? std::min(1000.0f, std::max(0.0f, v)) : 0.0f; }  // (the kernel's own limits)

/* The Blockout `g` is or lies in. */
const GameObject *blockout_at(const GameObject *g) {
  for (; g; g = g->parent)
    if (g->get<Blockout>()) return g;
  return nullptr;
}

bool at_or_below(const GameObject *g, const GameObject *top) {
  for (; g; g = g->parent)
    if (g == top) return true;
  return false;
}

const GameObject *named_object(const BlockoutPiece &bp) {
  return bp.owner && bp.owner->scene && !bp.mesh_object.empty() ? bp.owner->scene->find_by_name(bp.mesh_object) : nullptr;
}

/* Whether the mesh pieces of `from`, and of the Blockouts they use in turn, reach a piece of `goal`: a loop (the pieces' meshes would
 * need each other). A chain of more than eight Blockouts counts as one. */
bool reaches(const GameObject &from, const GameObject &goal, int depth) {
  if (depth > 8) return true;
  std::vector<const GameObject *> pieces;
  blockout_piece_objects(from, pieces);
  for (const GameObject *p : pieces) {
    const BlockoutPiece *bp = p->get<BlockoutPiece>();
    if (!bp || bp->shape != (int)blockout::Shape::Mesh || bp->opening != 0) continue;
    const GameObject *next = blockout_at(named_object(*bp));
    if (next && (next == &goal || reaches(*next, goal, depth + 1))) return true;
  }
  return false;
}

/* The object a mesh piece uses, or null with the reason in `why`. */
const GameObject *resolve_mesh_piece(const BlockoutPiece &bp, std::string *why) {
  auto refuse = [&](const std::string &text) -> const GameObject * {
    if (why) *why = text;
    return nullptr;
  };
  if (bp.mesh_object == "<Linked cutter>" && bp.owner && bp.owner->parent) {
    const auto *parent = bp.owner->parent;
    const auto *filter = parent->mesh_filter();
    if (parent->get<Blockout>() || !filter || !filter->mesh ||
        !filter->mesh->face_count() || !parent->evaluated_mesh_shared(0))
      return refuse("linked cutter mesh is missing or empty");
    return parent;
  }
  if (bp.mesh_object.empty()) return refuse("no Mesh Object is chosen");
  const GameObject *bo = bp.owner ? blockout_of_piece(*bp.owner) : nullptr;
  const GameObject *t = named_object(bp);
  const std::string quoted = "'" + bp.mesh_object + "'";
  if (!bp.owner || !bp.owner->scene) return refuse("it is not in a scene");
  if (!t) return refuse(quoted + " is not in the scene");
  if (bo && at_or_below(t, bo)) return refuse(quoted + " is this Blockout or one of its pieces");
  if (bo) {
    const GameObject *other = blockout_at(t);
    if (other && reaches(*other, *bo, 0)) return refuse(quoted + " is built from this Blockout's own pieces");
  }
  const MeshFilter *mf = t->get<MeshFilter>();
  if (!mf || !mf->mesh) return refuse(quoted + " has no mesh");
  if (!t->evaluated_mesh_shared(0)) return refuse(quoted + "'s mesh is not ready");
  if (mf->mesh->face_count() == 0) return refuse(quoted + "'s mesh has no faces");
  return t;
}

}  // namespace

std::string BlockoutPiece::mesh_problem() const {
  std::string why;
  if (shape == (int)blockout::Shape::Mesh && opening == 0) resolve_mesh_piece(*this, &why);
  return why;
}

std::string blockout_outline_text(const std::vector<Vec2> &points) {
  std::string s;
  for (const Vec2 &q : points) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%s%.9g %.9g", s.empty() ? "" : "; ", (double)q.x, (double)q.y);
    s += buf;
  }
  return s;
}

/* Numbers separated by spaces, commas or semicolons; an odd count or a word that is no number is refused. */
bool blockout_outline_from_text(const std::string &text, std::vector<Vec2> &out) {
  std::vector<float> v;
  std::string tok;
  auto flush = [&]() -> bool {
    if (tok.empty()) return true;
    char *end = nullptr;
    const double d = std::strtod(tok.c_str(), &end);
    const bool whole = end != nullptr && end != tok.c_str() && *end == '\0';  // (read before the text is cleared: `end` points into it)
    tok.clear();
    if (!whole) return false;
    v.push_back((float)d);
    return true;
  };
  for (char c : text) {
    if (c == ' ' || c == ',' || c == ';' || c == '\t' || c == '\n') {
      if (!flush()) return false;
    }
    else tok += c;
  }
  if (!flush() || v.size() % 2 != 0) return false;
  out.clear();
  for (size_t i = 0; i + 1 < v.size(); i += 2) out.push_back(Vec2(v[i], v[i + 1]));
  return true;
}

void blockout_piece_bounds(const BlockoutPiece &p, Vec3 &lo, Vec3 &hi) {
  if (blockout_preset_bounds(p, lo, hi)) return;  // (round 500: a preset's box: its bottom on the origin)
  const int k = std::min(7, std::max(0, p.shape));
  const float r = std::fabs(finite_bits(p.radius) ? p.radius : 0.0f), h = std::fabs(finite_bits(p.height) ? p.height : 0.0f) * 0.5f;
  if (k == 0 || k == 3 || k == 4) {
    const Vec3 s = p.box_size() * 0.5f;
    lo = Vec3(-std::fabs(s.x), -std::fabs(s.y), -std::fabs(s.z)), hi = Vec3(std::fabs(s.x), std::fabs(s.y), std::fabs(s.z));
  }
  else if (k == 1) lo = Vec3(-r, -h, -r), hi = Vec3(r, h, r);
  else if (k == 2) blockout_sphere_bounds(p, lo, hi);
  else if (k == 5) lo = Vec3(-r, -r, -h), hi = Vec3(r, r, h);  // (the arch's circle: its rim reaches no further than the radius)
  else if (k == 6) {
    float x0 = 0.0f, x1 = 0.0f, z0 = 0.0f, z1 = 0.0f;
    for (size_t i = 0; i < p.outline.size(); i++) {
      const Vec2 q = p.outline[i];
      if (!finite_bits(q.x) || !finite_bits(q.y)) continue;
      x0 = i ? std::min(x0, q.x) : q.x, x1 = i ? std::max(x1, q.x) : q.x, z0 = i ? std::min(z0, q.y) : q.y, z1 = i ? std::max(z1, q.y) : q.y;
    }
    lo = Vec3(x0, -h, z0), hi = Vec3(x1, h, z1);
  }
  else {
    lo = Vec3(-0.5f), hi = Vec3(0.5f);
    if (const GameObject *src = p.owner ? named_object(p) : nullptr)
      if (const MeshFilter *mf = src->get<MeshFilter>(); mf && mf->mesh && mf->mesh->vert_count() > 0) {
        const AABB b = mf->mesh->bounds();
        lo = b.min, hi = b.max;
      }
  }
}

float blockout_floor_below_origin(const BlockoutPiece &p) {
  if (p.shape == (int)blockout::Shape::Arch) return 0.0f;
  Vec3 lo, hi;
  blockout_piece_bounds(p, lo, hi);
  return finite_bits(lo.y) ? -lo.y : 0.0f;
}

void blockout_outline_insert(BlockoutPiece &p, int segment) {
  const size_t n = p.outline.size();
  if (n < 2 || segment < 0 || (size_t)segment >= n || n >= 256) return;
  const Vec2 a = p.outline[(size_t)segment], b = p.outline[((size_t)segment + 1) % n];
  const auto old = p.outline;
  p.outline.insert(p.outline.begin() + segment + 1, Vec2(0.5f * (a.x + b.x), 0.5f * (a.y + b.y)));
  if (!p.is_preset()) remap_outline_sides(p,old);
}

void blockout_outline_move(BlockoutPiece &p, const BlockoutPiece &before, int index, float x, float z) {
  p = before;
  if (index < 0 || (size_t)index >= p.outline.size() || !finite_bits(x) || !finite_bits(z)) return;
  p.outline[(size_t)index] = Vec2(x, z);
}

Vec3 BlockoutPiece::box_size() const {
  if (opening == 0) return {safe_len(size.x), safe_len(size.y), safe_len(size.z)};
  /* A head at or under the sill leaves a box of no height: the kernel skips it and the status names it. */
  const float up = finite_bits(head) && finite_bits(sill) ? std::max(0.0f, head - sill) : std::numeric_limits<float>::quiet_NaN();
  return {safe_len(width), up, safe_len(depth)};
}

Mat4 BlockoutPiece::shape_offset() const {
  if (opening == 0) return Mat4::identity();
  const float mid = finite_bits(head) && finite_bits(sill) ? 0.5f * (head + sill) : 0.0f;
  return Mat4::translate({0.0f, mid, 0.0f});
}

/* Typed or scripted numbers can be anything. Counts are held to what the kernel takes. A size that is not finite, or none at
 * all, goes through as it is: the kernel skips such a piece and names it, so the Inspector can say which. */
blockout::Piece BlockoutPiece::to_piece(uint64_t id, const Mat4 &to_blockout, std::string *mesh_why, const GameObject **source) const {
  auto len = safe_len;
  blockout::Piece p;
  p.id = id;
  p.shape = (blockout::Shape)std::min(7, std::max(0, shape));
  p.op = (blockout::Op)std::min(2, std::max(0, operation));
  p.size = box_size();
  p.radius = len(radius);
  p.height = len(height);
  p.segments = std::min(256, std::max(3, segments));
  p.rings = std::min(128, std::max(2, rings));
  p.steps = std::min(256, std::max(1, steps));
  p.fill_under = fill_under;
  p.inner_radius = len(inner_radius);
  p.angle = finite_bits(angle) ? std::min(1e6f, std::max(-1e6f, angle)) : angle;
  p.outline = outline;  // (any count: the kernel names an outline of more than 256 or fewer than 3 corners)
  if (p.shape == blockout::Shape::Mesh && opening == 0) {
    std::string why;
    const GameObject *src = resolve_mesh_piece(*this, &why);
    if (mesh_why) *mesh_why = why;
    if (source) *source = src;
    if (src) {
      /* The evaluated mesh, held (the build reads it on a worker while an edit writes a copy), and a number for what it holds: the
       * object, the mesh's own identity and versions - an edit, a deformation, another mesh or another object each change it. */
      p.mesh = src->evaluated_mesh_shared(0);
      uint64_t key = hash_mix(kFnvBasis, src->id);
      key = hash_mix(key, src->evaluated_key(0));
      if (p.mesh) key = hash_mix(hash_mix(hash_mix(key, p.mesh->uid.v), p.mesh->version), p.mesh->deform_version);
      p.mesh_key = key;
    }
  }
  p.blend = finite_bits(blend) ? std::min(100.0f, std::max(0.0f, blend)) : 0.0f;
  p.to_blockout = to_blockout;
  if (opening != 0) {  // (a box that cuts, its middle between the sill and the head above the origin)
    p.shape = blockout::Shape::Box, p.op = blockout::Op::Subtract, p.blend = 0.0f;
    p.to_blockout = to_blockout * shape_offset();
    return p;
  }
  p.room = room && shape_can_be_room(shape);
  p.wall = safe_thickness(wall), p.floor = safe_thickness(floor), p.ceiling = safe_thickness(ceiling);
  p.keep_walls = walls == 1;
  p.open_top = open_top;
  if (p.shape == blockout::Shape::Sphere) blockout_sphere_geometry(*this, p, mesh_why);
  return p;
}

bool blockout_room_growth(const blockout::Piece &p, RoomGrowth &out) {
  if (!p.room) return false;
  const float *f = p.to_blockout.m;  // (column-major: the columns are where the axes go)
  auto cross = [](const double a[3], const double b[3], double r[3]) {
    r[0] = a[1] * b[2] - a[2] * b[1], r[1] = a[2] * b[0] - a[0] * b[2], r[2] = a[0] * b[1] - a[1] * b[0];
  };
  auto length = [](const double v[3]) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); };
  double a[3], b[3], c[3], bc[3], ca[3], ab[3];
  for (int i = 0; i < 3; i++) a[i] = (double)f[i], b[i] = (double)f[4 + i], c[i] = (double)f[8 + i];
  cross(b, c, bc), cross(c, a, ca), cross(a, b, ab);
  const double det = std::fabs(a[0] * bc[0] + a[1] * bc[1] + a[2] * bc[2]);
  const double lbc = length(bc), lca = length(ca), lab = length(ab);
  if (!finite_bits(det) || !(det > 1e-12 * length(a) * length(b) * length(c)) || !(lbc > 0.0) || !(lca > 0.0) || !(lab > 0.0)) return false;
  const double tx = det / lbc, ty = det / lca, tz = det / lab;  // (the distance between a pair of the piece's opposite sides, per unit)
  const double wall = p.wall, floor = p.floor, ceiling = p.open_top ? 0.0 : p.ceiling;
  if (p.shape == blockout::Shape::Sphere) {
    out = {wall / tx, wall / tz, wall / ty, wall / ty, 1.0 / ty, 1.0 / ty};
    return true;
  }
  const double facet = p.shape == blockout::Shape::Cylinder ? std::cos(3.141592653589793 / (double)std::max(3, std::min(256, p.segments))) : 1.0;
  out = {wall / (tx * facet), wall / (tz * facet), floor / ty, ceiling / ty};
  // Thickness is measured perpendicular to the plane in Blockout space. Include shear
  // and non-uniform scale in the inverse-transpose just as the wedge builder does.
  out.floor_local_per_metre = out.roof_local_per_metre = 1.0 / ty;
  if (p.shape == blockout::Shape::Wedge) {
    const double h = std::fabs(p.size.y), depth = std::fabs(p.size.z), len = std::hypot(h,depth);
    if (len > 0) {
      double n[3];
      for (int i = 0; i < 3; ++i) n[i] = (depth*ca[i] + h*ab[i])/len;
      out.roof_local_per_metre = length(n)/det;
    }
  }
  return true;
}

Mat4 blockout_piece_matrix(const GameObject &piece, const GameObject &blockout) {
  Mat4 m = Mat4::identity();
  for (const GameObject *g = &piece; g && g != &blockout; g = g->parent) m = g->local_matrix() * m;
  return m;
}

/* ===================================================================== */
/* A styled window's pieces (round 498, task 0482)                        */
/* ===================================================================== */

namespace {

/* What a made piece is. The kernel adds before it subtracts, so a frame added next to the window's hole would be cut by it. The window is therefore made as
 * a blank (Add: the whole hole's shape, as deep as the frame) that the Subtract pieces carve: the reveal in front of and behind the frame (the whole hole's
 * shape), and the lights (one cell each, so the bars between them stay) - cut short of the pane, which stays as a thin sheet of the blank. What is left in
 * the wall is the frame, the bars and the pane; with no wall behind it (a window in the air) the blank stands there as well. The faces of the Subtract
 * pieces that bound what is left are the frame's and the pane's, so the part says which class each side is (window_face_class). */
enum WindowPart : int {
  kPartBlank = 1, kPartBoard, kPartRevealFront, kPartRevealBack, kPartLight, kPartLightFront, kPartLightBack,
  /* Round 499, a door's: a Revolving door's ring (Add) and its drum (Subtract). The numbers 8 to 17 were round 499's swung-leaf cutters and leaf; round 515 made the leaf an
   * object of its own (ADR 0136), so they are gone and the ring and the drum keep theirs. */
  kPartRing = 18, kPartDrum = 19,
  /* Round 547 (ADR 0149): a styled opening's frame, bars, sill board and pane are objects, so the kernel makes only the clear hole through the wall. */
  kPartHole = 20
};
constexpr int kPartDoorFlag = 0x20;  // (added to the part of anything a door makes: its Glass is the Leaf class)
constexpr uint64_t kBoardFlag = 0x8000;  // (in the index field: the window has a sill board, so the hole's floor is its top)

uint64_t window_piece_id(uint64_t owner, int part, uint32_t index, bool board) {
  return kBlockoutGeneratedBit | ((uint64_t)part << 48) | ((uint64_t)(index & 0x7FFF) | (board ? kBoardFlag : 0)) << 32 | (owner & 0xFFFFFFFFull);
}
int window_part(uint64_t id) { return (int)((id >> 48) & 0x7F); }

/* A window's numbers made safe, in its own space (x across, y up from its floor line, z through the wall). */
struct WindowShape {
  int style = 0;
  float w = 0, sill = 0, head = 0, h = 0, depth = 0;
  float fw = 0, bw = 0;     // frame width, bar width
  float fd = 0, gt = 0;     // frame depth, glass thickness
  int nx = 1, ny = 1;       // lights across and up
  float rise = 0;           // Arched: the head's rise (its semi-axis up)
  bool glass = false, board = false;  // (a window's pane and sill board; a door has neither: its leaf is an object, ADR 0136)
  float overhang = 0;
  float board_t = 0.05f;    // the sill board's thickness
  /* Round 499: a door's shape. `arched` and `round` say what the head and the whole are (the style numbers of a door and a window differ). */
  bool door = false, arched = false, round = false, sliding = false, revolving = false, doubled = false;
  float open = 0;           // the leaf's Open Amount, held to 0..1 (NaN: 0)
  int hinge = 0, slide = 0; // 0 Left (-X), 1 Right (+X)
  float drum = 0, ring = 0; // Revolving: the drum's radius and the ring's thickness (the wall's)
  float entry = 0;          // Revolving: the width of the two entries cut through the ring (the door's Width, held under the drum's diameter)
};

constexpr float kBoardThickness = 0.05f;
constexpr float kOpeningOvershoot = 0.1f;  // (blockout_stand_opening: Depth is the wall's thickness + 0.2)
constexpr float kSmallest = 1e-4f;  // (a part thinner than this is left out: the kernel would skip it and name it)
constexpr float kSlidingLeafMax = 10.0f;  // (a Sliding leaf stands on the wall's face and may be thick; 10 m is the most a number of it makes)
constexpr float kDrumMax = 100.0f;        // (a Revolving drum's largest radius: a bigger number is held to it, as the other pieces' sizes are held to kBlockoutMaxSize)
constexpr float kEntryShare = 1.6f;       // (the entries through a Revolving door's ring are at most this many drum radii wide: eight tenths of its diameter)
constexpr float kLeafShare = 0.6f;  // (a leaf in the frame is at most this much of the frame's depth, so that it and its hinge stay inside the frame's slab)

bool window_shape(const BlockoutPiece &bp, WindowShape &s, float *max_width = nullptr) {
  const bool door = bp.is_styled_door();
  if (!door && !bp.is_styled_window()) return false;
  /* Only the numbers the style reads must be finite: a NaN Drum Radius on a Single door is read by nothing and does not turn it into the plain hole. A window reads the
   * numbers it did in round 498. */
  const bool round_door = door && bp.style == kDoorRevolving;
  std::vector<float> vals{bp.width, bp.head, bp.sill, bp.depth};
  if (!door) vals.insert(vals.end(), {bp.frame_width, bp.frame_depth, bp.arch_rise, bp.sill_overhang});
  else {
    if (!round_door) vals.push_back(bp.frame_width), vals.push_back(bp.frame_depth);
    if (bp.style == kDoorArched) vals.push_back(bp.arch_rise);
    if (round_door) vals.push_back(bp.drum_radius);
  }
  for (float v : vals)
    if (!finite_bits(v)) return false;
  s.door = door;
  s.style = bp.style;
  s.arched = door ? bp.style == kDoorArched : bp.style == kWindowArched;
  s.round = !door && bp.style == kWindowRound;
  s.sliding = door && bp.style == kDoorSliding, s.revolving = door && bp.style == kDoorRevolving, s.doubled = door && bp.style == kDoorDouble;
  s.w = std::fabs(bp.width), s.depth = std::fabs(bp.depth), s.sill = bp.sill, s.head = bp.head, s.h = bp.head - bp.sill;
  if (!(s.w >= kBlockoutMinSize) || !(s.h >= kBlockoutMinSize) || !(s.depth >= kBlockoutMinSize) || s.w > kBlockoutMaxSize || s.h > kBlockoutMaxSize ||
      s.depth > kBlockoutMaxSize || std::fabs(s.sill) > kBlockoutMaxSize)
    return false;
  s.fd = std::min(s.depth, std::max(kBlockoutMinSize, std::fabs(bp.frame_depth)));
  s.gt = std::min(0.03f, 0.4f * s.fd);
  s.glass = bp.glass;
  s.board = !door && bp.sill_board && s.style != kWindowFixed && s.style != kWindowRound;
  if (door) {
    /* The leaf: the thickness asked for, held inside the frame's slab when the leaf stands in the frame (a Sliding leaf is on the wall's face and may be any thickness); a
     * Revolving door has none. NaN is not asked (the numbers above are finite); an Open Amount that is NaN is closed. */
    const float lt = std::min(kBlockoutMaxSize, std::max(kBlockoutMinSize, finite_bits(bp.leaf_thickness) ? std::fabs(bp.leaf_thickness) : 0.04f));
    s.glass = false;  // (round 515: the leaf is an object of its own, not a pane in the Blockout's mesh)
    s.gt = s.sliding ? std::min(lt, kSlidingLeafMax) : std::min(lt, kLeafShare * s.fd);
    s.open = finite_bits(bp.open_amount) ? std::min(1.0f, std::max(0.0f, bp.open_amount)) : 0.0f;
    s.hinge = bp.hinge_side == 1 ? 1 : 0, s.slide = bp.slide_direction == 1 ? 1 : 0;
    s.drum = std::min(kDrumMax, std::max(kBlockoutMinSize, finite_bits(bp.drum_radius) ? std::fabs(bp.drum_radius) : 1.0f));
    s.ring = std::max(0.05f, s.depth - 2.0f * kOpeningOvershoot);  // (one wall's thickness: a door's Depth is the wall and 0.1 m each side)
    s.entry = std::min(s.w, kEntryShare * s.drum);
    if (s.revolving) return true;
  }
  s.overhang = std::min(kBlockoutMaxSize, std::max(0.0f, bp.sill_overhang));  // (a negative reach is none)
  if (s.overhang < 0.002f) s.overhang = 0.0f;  // (a board standing out less than 2 mm is flush with the wall: no sliver of it)
  s.board_t = kBoardThickness;
  s.nx = door ? 1 : s.style == kWindowDouble ? 2 : s.style == kWindowGrid ? std::min(12, std::max(1, bp.panes_across)) : 1;
  s.ny = door ? 1 : s.style == kWindowGrid ? std::min(12, std::max(1, bp.panes_up)) : 1;
  float fw = std::min(kBlockoutMaxSize, std::max(kBlockoutMinSize, std::fabs(bp.frame_width)));
  const float bar_ratio = !door && s.style == kWindowDouble ? 1.0f : 0.5f;
  /* Frame and bars together never take more than seven tenths of either side: a light is always left (a frame wider than half the window is held to it). A door's
   * frame is its two jambs and its head: one frame's width up, none at the bottom. */
  const float across = 2.0f + (float)(s.nx - 1) * bar_ratio, up = (door ? 1.0f : 2.0f) + (float)(s.ny - 1) * bar_ratio;
  float limit = std::min(0.7f * s.w / across, 0.7f * s.h / up);
  if (s.arched) {
    s.rise = bp.arch_rise > 0.0f ? bp.arch_rise : 0.5f * s.w;
    s.rise = std::min(s.h, std::max(kBlockoutMinSize, s.rise));
    limit = std::min(limit, 0.45f * s.rise);
  }
  if (max_width) *max_width = limit;
  fw = std::min(fw, limit);
  s.fw = std::max(1e-3f, fw), s.bw = s.fw * bar_ratio;
  /* A swung leaf is at most as thick as the frame is wide: its outer face then stays half a leaf inside the reveal's plane (x = +-Width / 2) at any angle, where a thicker one
   * lay on it or past it near Open Amount 1 (the door sweep's seed 1830). */
  if (door && !s.sliding && !s.arched) s.gt = std::min(s.gt, s.fw);
  return finite_bits(s.fw) && finite_bits(s.rise) && s.fw > 0.0f;
}

/* The field path (a grid of `cell` metres) cannot show a part much finer than a cell. Round 547 moved a window's and a door's frame, bars, sill board and pane out of the kernel (they are objects: ADR
 * 0149), so what is left to hold is a Revolving door's drum and ring: a drum under a cell and a half is no round passage the grid shows (the plain hole), the entries are the passage, and a thin ring is
 * held at a cell. The clear hole of any other style is a plain box (or an arch, an ellipse) the grid meshes like any piece. False: the plain hole. */
bool fit_to_grid(WindowShape &s, float cell, BlockoutWindowFit &fit) {
  const float limit = 1.499f * cell;
  fit.door = s.door;
  if (!s.revolving) return true;
  if (s.drum < limit) return fit.plain = true, fit.narrowest = s.drum, false;
  if (s.entry < limit) return fit.plain = true, fit.narrowest = s.entry, false;  // (the entries are the passage: none the grid shows, no door)
  if (s.ring < limit) fit.coarse = true, fit.narrowest = s.ring, fit.frame = s.ring, s.ring = cell;
  return true;
}

/* The pieces being made: each is placed by `base` (the window's matrix in the Blockout's space) times a matrix of the window's own space. */
struct WindowMaker {
  const WindowShape &s;
  uint64_t owner;
  const Mat4 &base;
  std::vector<blockout::Piece> &out;
  uint32_t index = 0;

  blockout::Piece start(int part, blockout::Op op, blockout::Shape shape) {
    blockout::Piece p;
    p.id = window_piece_id(owner, part | (s.door ? kPartDoorFlag : 0), index++, false);
    p.op = op, p.shape = shape;
    return p;
  }
  void box(int part, blockout::Op op, float x0, float x1, float y0, float y1, float z0, float z1) {
    if (!(x1 - x0 > kSmallest) || !(y1 - y0 > kSmallest) || !(z1 - z0 > kSmallest)) return;
    blockout::Piece p = start(part, op, blockout::Shape::Box);
    p.size = Vec3(x1 - x0, y1 - y0, z1 - z0);
    p.to_blockout = base * Mat4::translate(Vec3(0.5f * (x0 + x1), 0.5f * (y0 + y1), 0.5f * (z0 + z1)));
    out.push_back(std::move(p));
  }
  /* A vertical column of `radius` from y0 to y1 about the window's axis (a Revolving door's drum and ring). */
  void column(int part, blockout::Op op, float radius, float y0, float y1) {
    if (!(radius > kSmallest) || !(y1 - y0 > kSmallest)) return;
    blockout::Piece p = start(part, op, blockout::Shape::Cylinder);
    p.radius = radius, p.height = y1 - y0, p.segments = 32;
    p.to_blockout = base * Mat4::translate(Vec3(0.0f, 0.5f * (y0 + y1), 0.0f));
    out.push_back(std::move(p));
  }
  /* The clear hole through the wall (round 547, ADR 0149): ONE Subtract piece, the opening's whole shape from the floor line (Sill) to the Head, as deep as the Depth. A rectangle is a Box; an Arched or
   * Round head is one Outline prism (the outline in the piece's XZ plane, the prism's axis turned onto the opening's Z, the piece's -Z up). */
  void hole() {
    using blockout::Op;
    const float hd = 0.5f * s.depth;
    /* With a sill board the hole goes down through the board's thickness across the opening's width: the board (the Frame object's) fills the notch, so no face of the wall lies in the plane of the board's top
     * where the strips in front of and behind the frame would flicker between the two. */
    const float floor_y = s.sill - (s.board ? s.board_t : 0.0f);
    if (!s.round && !s.arched) return box(kPartHole, Op::Subtract, -0.5f * s.w, 0.5f * s.w, floor_y, s.head, -hd, hd);
    blockout::Piece p = start(kPartHole, Op::Subtract, blockout::Shape::Outline);
    p.height = s.depth;
    auto point = [&](float x, float y) {
      const Vec2 q(x, -y);  // (the piece's z is the opening's -y)
      if (p.outline.empty() || p.outline.back().x != q.x || p.outline.back().y != q.y) p.outline.push_back(q);
    };
    const float a = 0.5f * s.w;
    if (s.round) {
      const float b = 0.5f * s.h, cy = s.sill + b;
      for (int i = 0; i < 32; i++) {
        const float t = 6.28318530717958647692f * (float)i / 32.0f;
        point(a * std::cos(t), cy + b * std::sin(t));
      }
    }
    else {
      const float spring = std::max(s.head - s.rise, s.sill), b = s.head - spring;
      point(-a, floor_y), point(a, floor_y);
      for (int i = 0; i <= 16; i++) {
        const float t = 3.14159265358979323846f * (float)i / 16.0f;
        point(a * std::cos(t), spring + b * std::sin(t));
      }
    }
    Mat4 m(0);  // (local x -> X, local y -> +Z, local z -> -Y: a turn, no angle computed)
    m.m[0] = 1.0f, m.m[6] = 1.0f, m.m[9] = -1.0f, m.m[15] = 1.0f;
    p.to_blockout = base * m;
    out.push_back(std::move(p));
  }
};

/* The class of a face of a styled opening's piece (round 498; round 547: the frame and the pane are objects now). The hole's faces are the reveal (Cut); a Revolving door's ring is Solid. */
int window_face_class(const blockout::Piece &p, uint32_t) {
  const int part = window_part(p.id) & ~kPartDoorFlag;
  return part == kPartRing ? kClassSolid : kClassCut;
}

/* A Revolving door's pieces (round 499): its drum and ring - the blocked-out space, not a part. Every other styled opening is a hole (blockout_opening_cut). The leaf is no piece: it is an
 * object of its own under the door (round 515, ADR 0136), so the doorway is the same whatever Open Amount, Hinge Side, Leaf and Leaf Thickness say. */
void ring_pieces(WindowMaker &mk) {
  using blockout::Op;
  const WindowShape &s = mk.s;
  mk.column(kPartRing, Op::Add, s.drum + s.ring, s.sill, s.head);  // (the drum cut through the wall and a ring of the wall's thickness round it)
  mk.column(kPartDrum, Op::Subtract, s.drum, s.sill, s.head);
  /* The two entries: a box of the door's Width (held to 1.6 drum radii) from the floor line to the head, along the door's Z through the ring on both sides (and 5 cm past it),
   * so that one walks in at one side, through the drum and out at the other. The ring is closed on either side of them. */
  const float reach = s.drum + s.ring + 0.05f;
  mk.box(kPartDrum, Op::Subtract, -0.5f * s.entry, 0.5f * s.entry, s.sill, s.head, -reach, reach);
}

}  // namespace

bool blockout_window_pieces(const BlockoutPiece &bp, uint64_t owner, const Mat4 &to_blockout, std::vector<blockout::Piece> &out, float grid_cell, BlockoutWindowFit *fit) {
  WindowShape s;
  if (owner > 0xFFFFFFFFull || !window_shape(bp, s)) return false;
  if (grid_cell > 0.0f) {
    BlockoutWindowFit f;
    f.id = owner;
    const bool built = fit_to_grid(s, grid_cell, f);
    if (fit) *fit = f;
    if (!built) return false;
  }
  if (!s.revolving) return blockout_opening_cut(bp, owner, to_blockout, out);
  const size_t first = out.size();
  WindowMaker mk{s, owner, to_blockout, out};
  ring_pieces(mk);
  return out.size() != first;
}

/* One opening's clear hole as ONE kernel piece (kPartHole) at `to_blockout`: the Blockout's snapshot calls it once for each place the opening stands at (round 547: once; round 546's Array and Mirror
 * on an opening: once for each copy). False (nothing appended): not a styled opening, a Revolving door (its ring and drum are blockout_window_pieces'), or numbers that make nothing. */
bool blockout_opening_cut(const BlockoutPiece &bp, uint64_t owner, const Mat4 &to_blockout, std::vector<blockout::Piece> &out) {
  WindowShape s;
  if (owner > 0xFFFFFFFFull || !window_shape(bp, s) || s.revolving) return false;
  const size_t first = out.size();
  WindowMaker mk{s, owner, to_blockout, out};
  mk.hole();
  return out.size() != first;
}

void blockout_window_set_style(BlockoutPiece &p, int style) { blockout_opening_set_style(p, style); }  // (held to the words of the piece's own kind: safe for a door)

void blockout_opening_set_style(BlockoutPiece &p, int style) {
  const int before = p.style, top = (p.opening == 1 ? kBlockoutDoorStyles : kBlockoutWindowStyles) - 1;
  p.style = std::min(top, std::max(0, style));
  blockout_piece_edited(p, before, p.opening);
}

void blockout_opening_preset(int opening, int style, float &width, float &head) {
  if (opening == 1) {
    width = style == kDoorDouble ? 1.8f : style == kDoorRevolving ? 1.2f : 0.9f;
    head = 2.1f;
    return;
  }
  width = style == kWindowDouble ? 1.5f : 1.2f;
  head = 2.0f;
}

void blockout_piece_edited(BlockoutPiece &p, int style_before, int opening_before) {
  /* Style is shared by doors and windows (round 499): a piece that is no opening has none, and one switched between Door and Window starts at Opening Only - a window's
   * Grid is no door's Revolving. A door keeps its own. */
  if (p.opening != 0) p.preset = 0;  // (round 500: a door or window is no preset)
  if (p.preset < 0 || p.preset >= kBlockoutPresets) p.preset = 0;
  if (p.preset > 0) p.room = false;
  if (p.opening == 0 || p.opening != opening_before) p.style = 0;
  p.style = std::min(p.opening == 1 ? kBlockoutDoorStyles - 1 : kBlockoutWindowStyles - 1, std::max(0, p.style));
  /* A new style brings its preset size, but only over the old style's: a width or head somebody typed is theirs. The opening's centre does not move (Width grows about it). */
  if (p.opening != 0 && p.opening == opening_before && p.style != style_before && style_before >= 0 && style_before < (p.opening == 1 ? kBlockoutDoorStyles : kBlockoutWindowStyles) &&
      !(p.opening == 2 && style_before == kWindowRound)) {
    float ow, oh, nw, nh;
    blockout_opening_preset(p.opening, style_before, ow, oh);
    blockout_opening_preset(p.opening, p.style, nw, nh);
    /* By value: a size typed that equals the old style's preset counts as untouched. A Round window is the exception: its Head is its circle's (Sill + Width), which is no
     * preset, so leaving Round keeps the numbers (round 498's rule, which its tests pin: Round to Single stays 1.2 x 2.1). */
    if (p.width == ow && p.head == oh) p.width = nw, p.head = nh;
  }
  /* A Round window starts as a circle: Head = Sill + Width. Width or Head may be changed afterwards (an ellipse). */
  if (p.opening == 2 && p.style == kWindowRound && style_before != kWindowRound && finite_bits(p.width) && finite_bits(p.sill) && p.width > 0.0f)
    p.head = std::min(kBlockoutMaxSize, p.sill + p.width);
}

size_t blockout_user_piece_count(const std::vector<blockout::Piece> &pieces) {
  size_t n = 0;
  std::unordered_set<uint64_t> windows;
  for (const blockout::Piece &p : pieces)  // (one per object: a plain piece, or the owner of made pieces - a styled window's parts, an opening's copies, round 546)
    if (windows.insert(blockout_piece_owner(p.id)).second) n++;
  return n;
}

namespace {

/* The surface notes of a piece (round 482): its own materials, and where its texture starts. */
BlockoutSurface::Piece surface_of(const BlockoutPiece &bp, uint64_t id) {
  BlockoutSurface::Piece sp;
  sp.id = id;
  for (int k = 0; k < kBlockoutClasses; k++)
    if (k != kClassLeaf) sp.materials[k] = bp.material[k];  // (round 515: the Leaf material is read by the leaf object, no face of the mesh has it)
  sp.offset_u = finite_bits(bp.texture_offset_u) ? bp.texture_offset_u : 0.0f;
  sp.offset_v = finite_bits(bp.texture_offset_v) ? bp.texture_offset_v : 0.0f;
  sp.rotation = finite_bits(bp.texture_rotation) ? bp.texture_rotation : 0.0f;
  sp.texture_scale = local_scale(bp.texture_scale);
  sp.material_blend = seam_width(bp.material_blend,0.0f);
  for (int k = 0; k < kBlockoutClasses; ++k)
    if (k != kClassLeaf) sp.class_scale[k] = local_scale(bp.class_scale[k]);
  sp.face_surfaces = bp.face_surfaces;
  return sp;
}

/* A styled window: its made pieces, each with the window's surface notes. False: the window is built plain. */
bool collect_window(const BlockoutPiece &bp, uint64_t id, std::vector<blockout::Piece> &pieces, BlockoutSnapshotNotes *notes, float grid_cell) {
  std::vector<blockout::Piece> made;
  BlockoutWindowFit fit;
  const bool built = blockout_window_pieces(bp, id, Mat4::identity(), made, grid_cell, &fit);
  if (notes && (fit.coarse || fit.plain)) notes->window_fits.push_back(fit);
  if (!built) return false;
  const bool ring = bp.is_styled_door() && bp.style == kDoorRevolving;  // (round 547: the Solid and Glass materials are the frame's and the glass's objects', except a ring's)
  for (blockout::Piece &p : made) {
    if (notes) {
      BlockoutSurface::Piece sp = surface_of(bp, p.id);
      if (!ring) sp.materials[kClassSolid].clear(), sp.materials[kClassGlass].clear();
      notes->surface.pieces.push_back(std::move(sp));
    }
    pieces.push_back(std::move(p));
  }
  return true;
}

/* A preset: its made pieces, each with the preset's surface notes; what it says about the grid goes to the status as a warning line. */
void collect_preset(const GameObject &g, const BlockoutPiece &bp, const Mat4 &m, std::vector<blockout::Piece> &pieces, BlockoutSnapshotNotes *notes, float grid_cell) {
  std::vector<blockout::Piece> made;
  std::vector<std::string> said;
  const bool stacked = notes && blockout_piece_stack_live(g);
  const Mat4 frame = stacked ? Mat4::identity() : m;
  const bool built = blockout_preset_pieces(bp, g.id, frame, made, grid_cell, &said);
  if (!built) {
    if (notes) notes->refused.push_back({g.id, said.empty() ? "its numbers make nothing" : said[0]});
    return;
  }
  if (notes)
    for (const std::string &line : said) notes->swing_cuts.push_back(std::string(kBlockoutPresetNames[std::min(kBlockoutPresets - 1, std::max(0, bp.preset))]) + " '" + g.name + "': " + line);
  const size_t first_stack = notes ? notes->surface.stacks.size() : 0;
  for (blockout::Piece &p : made) {
    if (notes) {
      notes->surface.pieces.push_back(surface_of(bp, p.id));
      const Mat4 operand_to_piece = p.to_blockout;
      if (stacked) p.to_blockout = m * operand_to_piece;
      blockout_piece_stack_note(g, p, pieces.size(), notes->surface, stacked ? &operand_to_piece : nullptr);
    }
    pieces.push_back(std::move(p));
  }
  if (notes) blockout_preset_stack_keys(notes->surface, first_stack);
}

/* A styled door or window whose size is past what the pieces are held to (kBlockoutMaxSize: the numbers are finite, so the plain hole the kernel gets for a style it cannot
 * make would be one of 1e6 m and spoil every later build): it is left out and the status names it, before any piece of it is made. */
constexpr float kStyledDoorMax = 100.0f;  // (a styled door bigger than this in any size is left out: the kernel meets float limits long before 10000 m - 1000 m wide Arched doors gave faces on top of each other on the exact path)
bool styled_too_large(const BlockoutPiece &bp) {
  const float v[] = {bp.width, bp.depth, bp.sill, bp.head};
  for (float x : v)
    if (!finite_bits(x)) return false;
  return std::fabs(bp.width) > kStyledDoorMax || std::fabs(bp.depth) > kStyledDoorMax || std::fabs(bp.sill) > kStyledDoorMax || std::fabs(bp.head) > kStyledDoorMax ||
         std::fabs(bp.head - bp.sill) > kStyledDoorMax;
}

/* Depth first, in the hierarchy's order. `to_here` is the product of the local matrices from the Blockout down to `g`'s
 * parent. A Blockout below is not entered: it is not this one's piece. */
bool has_sections(const GameObject &g) {
  for (auto *child : g.children)
    if ((child->active || blockout_partition_group(*child)) && !child->get<Blockout>() && (child->get<BlockoutSection>() || has_sections(*child))) return true;
  return false;
}

void collect(const GameObject &g, const Mat4 &to_here, std::vector<blockout::Piece> &pieces, BlockoutSnapshotNotes *notes, float grid_cell,
             bool joined, const std::shared_ptr<const blockout::Section> &inherited = {}) {
  for (const GameObject *c : g.children) {
    if ((!c->active && !blockout_partition_group(*c)) || c->get<Blockout>()) continue;
    const Mat4 m = to_here * c->local_matrix();
    auto section = inherited;
    float cell = grid_cell;
    if (auto *marker = c->get<BlockoutSection>()) {
      const auto st = marker->settings();
      section = blockout::section_snapshot(*c, *marker, m);
      const bool field = st.path == blockout::Path::Field || (st.path == blockout::Path::Auto && !blockout::crisp_available());
      cell = field ? st.cell : 0.f;
    }
    const size_t start = pieces.size();
    auto descend = [&] {
      if (joined) blockout::assign_section(*c, section, pieces, start);
      collect(*c, m, pieces, notes, cell, joined, section);
    };
    const BlockoutPiece *bp = c->get<BlockoutPiece>();
    if (bp && bp->enabled && bp->is_styled_door() && styled_too_large(*bp)) {  // (a window's huge numbers keep round 498's way)
      if (notes) notes->refused.push_back({c->id, "its size is over 100 m: a styled door that large is left out"});
      descend();
      continue;
    }
    if (bp && bp->enabled && bp->is_preset()) {  // (round 500: one piece, several kernel pieces; a preset that cannot be made is left out and named, never a plain box)
      collect_preset(*c, *bp, m, pieces, notes, cell);
      descend();
      continue;
    }
    const size_t first = pieces.size();  // (round 546: an opening's pieces from here on are copied for each of its placements)
    if (bp && bp->enabled && bp->is_styled_opening() && collect_window(*bp, c->id, pieces, notes, cell)) {
      for (size_t i = first; i < pieces.size(); i++) {
        const Mat4 cutter = pieces[i].to_blockout;
        pieces[i].to_blockout = m * cutter;
        const int part = window_part(pieces[i].id) & ~kPartDoorFlag;
        if (notes && (part == kPartHole || (part == kPartDrum && pieces[i].shape == blockout::Shape::Cylinder)))
          blockout_piece_stack_note(*c, pieces[i], i, notes->surface, nullptr, &cutter);
      }
      blockout_opening_copies(*c, m, first, pieces, notes ? &notes->surface : nullptr);
      descend();
      continue;
    }
    if (bp && bp->enabled) {
      std::string why;
      const GameObject *source = nullptr;
      blockout::Piece p = bp->to_piece(c->id, m, &why, &source);
      /* A mesh piece with no usable mesh is not the kernel's to meet: it is named here and the Blockout's status says why. */
      if (!why.empty()) {
        if (notes) notes->refused.push_back({c->id, why});
      }
      else {
        if (notes) {
          const Mat4 cutter = bp->shape_offset();
          blockout_piece_stack_note(*c, p, pieces.size(), notes->surface, nullptr, bp->opening ? &cutter : nullptr);
        }
        pieces.push_back(std::move(p));
        if (source && notes) notes->sources.push_back(source->id);
        if (notes) {
          notes->surface.pieces.push_back(surface_of(*bp, c->id));
          notes->surface.pieces.back().mesh_reference = source != nullptr;
        }
        if (bp->opening != 0) blockout_opening_copies(*c, m, first, pieces, notes ? &notes->surface : nullptr);  // (round 546)
      }
    }
    descend();
  }
}

}  // namespace

void blockout_piece_objects(const GameObject &blockout, std::vector<const GameObject *> &out) {
  for (const GameObject *c : blockout.children) {
    if (!c->active || c->get<Blockout>()) continue;
    const BlockoutPiece *bp = c->get<BlockoutPiece>();
    if (bp && bp->enabled) out.push_back(c);
    blockout_piece_objects(*c, out);
  }
}

void blockout_snapshot(const GameObject &blockout, std::vector<blockout::Piece> &pieces, blockout::Settings &settings, BlockoutSnapshotNotes *notes) {
  pieces.clear();
  if (notes) notes->refused.clear(), notes->sources.clear(), notes->window_fits.clear(), notes->swing_cuts.clear(), notes->surface = BlockoutSurface();
  const Blockout *b = blockout.get<Blockout>();
  settings = b ? b->settings() : blockout::Settings();
  if (notes && b) {
    notes->surface.scale = b->safe_texture_scale();
    for (int k = 0; k < kBlockoutClasses; ++k) notes->surface.class_scale[k] = local_scale(b->class_scale[k]);
    for (int k = 0; k < kBlockoutClasses; k++)
      if (k != kClassLeaf) notes->surface.materials[k] = b->material[k];  // (the Leaf material is the leaf object's)
  }
  /* A styled window meshed on the grid is made as the grid can show it (fit_to_grid). Whether it is: the Method says Field, or Auto in a build with no exact
   * path. (A cluster that Auto sends to the grid for a blend or an open mesh is not known here: its window is made for the exact path.) */
  const bool grid = settings.path == blockout::Path::Field || (settings.path == blockout::Path::Auto && !blockout::crisp_available());
  collect(blockout, Mat4::identity(), pieces, notes, grid && finite_bits(settings.cell) && settings.cell > 0.0f ? settings.cell : 0.0f, has_sections(blockout));
  if (notes && notes->surface.pieces.size() == pieces.size()) {
    // A lone cutter already owns every reveal. Changing just its Cut slot must
    // not split a coplanar threshold from the floor or renumber existing faces.
    const bool several_cuts = std::count_if(pieces.begin(), pieces.end(), [](const blockout::Piece &p) {
      return p.op != blockout::Op::Add;
    }) > 1;
    for (size_t i = 0; i < pieces.size(); ++i) {
      const auto &sp = notes->surface.pieces[i];
      bool keep = !sp.face_surfaces.empty() || sp.texture_scale > 0 || sp.material_blend > 0;
      for (int k = 0; k < kBlockoutClasses; ++k) {
        const bool lone_cut = k == kClassCut && !several_cuts && pieces[i].op == blockout::Op::Subtract;
        keep = keep || (!lone_cut && !sp.materials[k].empty()) || sp.class_scale[k] > 0;
      }
      pieces[i].preserve_surfaces = keep;
    }
  }
}

uint64_t blockout_snapshot_hash(const std::vector<blockout::Piece> &pieces, const blockout::Settings &settings, const BlockoutSnapshotNotes *notes) {
  uint64_t h = hash_mix(kFnvBasis, pieces.size());
  if (notes)
    for (const auto &r : notes->refused) h = hash_mix(hash_mix(h, r.first), fnv1a(r.second.data(), r.second.size()));
  h = mix_float(h, settings.cell);
  h = hash_mix(h, (uint64_t)settings.path);
  h = hash_mix(h, (uint64_t)(uint32_t)settings.blend_detail);
  h = hash_mix(h, (uint64_t)settings.max_cells);
  if (notes) {  // (round 482: a material, the scale or a piece's offset changes the slots and the UVs: the mesh is built again)
    const BlockoutSurface &s = notes->surface;
    h = mix_float(h, s.scale);
    for (int k = 0; k < kBlockoutClasses; ++k)
      if (s.class_scale[k] > 0) h = mix_float(hash_mix(h, k), s.class_scale[k]);
    for (const std::string &m : s.materials) h = hash_mix(h, fnv1a(m.data(), m.size()));
    for (const BlockoutSurface::Piece &sp : s.pieces) {
      h = hash_mix(h, sp.id);
      for (const std::string &m : sp.materials) h = hash_mix(h, fnv1a(m.data(), m.size()));
      h = mix_float(mix_float(mix_float(h, sp.offset_u), sp.offset_v), sp.rotation);
      h = mix_float(mix_float(h,sp.texture_scale),sp.material_blend);
      for (float v : sp.class_scale) h = mix_float(h,v);
      h = hash_mix(h,sp.face_surfaces.size());
      for (const auto &face : sp.face_surfaces) {
        h = hash_mix(hash_mix(h,face.side),fnv1a(face.material.data(),face.material.size()));
        h = mix_float(mix_float(h,face.scale),face.blend);
      }
    }
    for (const BlockoutSurface::Stack &st : s.stacks) h = hash_mix(hash_mix(h, st.index), st.key);  // (round 514: a piece's stack)
  }
  for (const blockout::Piece &p : pieces) {
    h = hash_mix(h, p.id);
    if (p.section) {
      const auto &section = *p.section;
      h = hash_mix(h, fnv1a(section.key.data(), section.key.size()));
      h = mix_bytes(h, section.frame.m, sizeof(section.frame.m));
      h = hash_mix(h, section.modifiers_hash);
      h = mix_float(h, section.settings.cell);
      h = hash_mix(h, (uint64_t)section.settings.path | ((uint64_t)section.settings.blend_detail << 8));
    }
    if (!p.cut_sections.empty()) h = hash_mix(h, fnv1a(p.cut_sections.data(), p.cut_sections.size()));
    h = hash_mix(h, (uint64_t)p.shape | (uint64_t)p.op << 8 | (uint64_t)(uint32_t)p.segments << 16 | (uint64_t)(uint32_t)p.rings << 40);
    for (int a = 0; a < 3; a++) h = mix_float(h, p.size[a]);
    h = mix_float(h, p.radius);
    h = mix_float(h, p.height);
    h = mix_float(h, p.blend);
    /* The round 480 shapes' numbers. */
    h = hash_mix(h, (uint64_t)(uint32_t)p.steps | (uint64_t)p.fill_under << 32 | (uint64_t)p.outline.size() << 33);
    h = mix_float(mix_float(h, p.inner_radius), p.angle);
    for (const Vec2 &q : p.outline) h = mix_float(mix_float(h, q.x), q.y);
    if (!p.points.empty()) h = mix_bytes(hash_mix(h, p.points.size()), p.points.data(), p.points.size() * sizeof(Vec3));  // (round 500: a convex piece's corners)
    h = hash_mix(h, p.mesh_key);
    h = hash_mix(h, (uint64_t)p.room | (uint64_t)p.keep_walls << 1 | (uint64_t)p.open_top << 2);
    h = mix_bytes(h, p.to_blockout.m, sizeof(p.to_blockout.m));
    if (!p.room) continue;  // (the thicknesses are read by a room only)
    h = mix_float(h, p.wall);
    h = mix_float(h, p.floor);
    h = mix_float(h, p.ceiling);
  }
  return h;
}

GameObject *blockout_of_piece(const GameObject &piece) {
  for (GameObject *a = piece.parent; a; a = a->parent)
    if (a->get<Blockout>()) return a;
  return nullptr;
}

/* ---- The objects mesh pieces use (round 480) ---- */

namespace {

/* The set the walk publishes. Read from any thread (the draw path, a collider build, a bake's gather): a count first, so a scene with no mesh
 * piece - nearly all of them - never takes the lock. */
std::mutex g_sources_lock;
std::unordered_set<uint64_t> g_sources;
std::atomic<size_t> g_sources_count{0};

}  // namespace

bool blockout_uses_as_piece(const GameObject &g) {
  if (g_sources_count.load(std::memory_order_relaxed) == 0) return false;
  std::lock_guard<std::mutex> lock(g_sources_lock);
  return g_sources.count(g.id) != 0;
}

void blockout_publish_piece_sources(std::vector<uint64_t> &&ids) {
  std::lock_guard<std::mutex> lock(g_sources_lock);
  g_sources.clear();
  g_sources.insert(ids.begin(), ids.end());
  g_sources_count.store(g_sources.size(), std::memory_order_relaxed);
}

/* ===================================================================== */
/* Handles                                                                */
/* ===================================================================== */

namespace {

BlockoutHandle make_handle(BlockoutHandle::Kind kind, int axis, Vec3 at, Vec3 dir, const char *name) {
  BlockoutHandle h;
  h.kind = kind, h.axis = axis, h.at = at, h.dir = dir, h.name = name;
  return h;
}

/* The direction in the XZ plane toward `toward` (+X when it is on the axis): which side of a round shape a handle sits on. */
Vec3 flat_toward(Vec3 toward) {
  Vec3 d(toward.x, 0.0f, toward.z);
  const float l = length(d);
  return l > 1e-6f && finite_bits(l) ? d * (1.0f / l) : Vec3(1.0f, 0.0f, 0.0f);
}

float finite_or(float v, float fallback) { return finite_bits(v) ? v : fallback; }

/* `v` along one axis and nothing along the others. (Written out: a local Vec3 filled through operator[] - which reaches
 * past its first member - and then copied was compiled by Apple clang as if only x had been written; the +-Y and +-Z
 * handles then had no place and no direction. Found by CI's macOS job in round 479.) */
Vec3 along_axis(int axis, float v) { return Vec3(axis == 0 ? v : 0.0f, axis == 1 ? v : 0.0f, axis == 2 ? v : 0.0f); }

/* The Blend handle (round 481): one more handle on a piece that takes a Blend radius, a radius outside the point of the piece's
 * surface that faces the viewer most - but never one whose line runs along the view ray (the mouse could not pull it: see
 * Editor::blockout_handle_view), so a candidate looking straight at the viewer is passed over for the next. The candidates are
 * the faces' middles of a box or a cylinder (a cylinder's side too, half way to its silhouette) and a sphere's surface half way
 * to its silhouette. A radius of 0 still has a place: a tenth of the piece's reach out, so the handle can be taken and pulled. */
void add_blend_handle(const BlockoutPiece &p, Vec3 toward, std::vector<BlockoutHandle> &out) {
  if (!p.takes_blend()) return;
  struct Candidate {
    Vec3 at, dir;
  };
  std::vector<Candidate> cands;
  float reach = 0.0f;  // the piece's largest half extent
  if (p.shape == 0) {
    const Vec3 h(std::fabs(finite_or(p.size.x, 0.0f)) * 0.5f, std::fabs(finite_or(p.size.y, 0.0f)) * 0.5f, std::fabs(finite_or(p.size.z, 0.0f)) * 0.5f);
    reach = std::max(h.x, std::max(h.y, h.z));
    for (int k = 0; k < 6; k++) {
      const int axis = k / 2;
      const float s = (k & 1) ? -1.0f : 1.0f;
      cands.push_back({along_axis(axis, s * (axis == 0 ? h.x : axis == 1 ? h.y : h.z)), along_axis(axis, s)});
    }
  }
  else {
    const float r = std::fabs(finite_or(p.radius, 0.0f)), hh = p.shape == 1 ? std::fabs(finite_or(p.height, 0.0f)) * 0.5f : r;
    reach = std::max(r, hh);
    const Vec3 ft = flat_toward(toward);
    if (p.shape == 1) {
      cands.push_back({Vec3(0.0f, hh, 0.0f), Vec3(0, 1, 0)});
      cands.push_back({Vec3(0.0f, -hh, 0.0f), Vec3(0, -1, 0)});
      const Vec3 side(-ft.z, 0.0f, ft.x), mid = normalize(ft + side);
      cands.push_back({mid * r, mid});
    }
    else {
      Vec3 d = cross(toward, Vec3(0.0f, 1.0f, 0.0f));
      if (!(length(d) > 1e-4f * std::max(1e-6f, length(toward)))) d = cross(toward, Vec3(1.0f, 0.0f, 0.0f));
      const float l = length(d), lt = length(toward);
      d = l > 1e-6f && finite_bits(l) ? d * (1.0f / l) : Vec3(1.0f, 0.0f, 0.0f);
      const Vec3 t = lt > 1e-6f && finite_bits(lt) ? toward * (1.0f / lt) : Vec3(0.0f, 1.0f, 0.0f);
      Vec3 mid = t * 0.8f + d * 0.6f;
      mid = mid * (1.0f / length(mid));
      cands.push_back({mid * r, mid});
    }
  }
  const float blend = finite_bits(p.blend) ? std::max(0.0f, p.blend) : 0.0f;
  const float offset = std::max(blend, std::max(0.05f, 0.1f * reach));
  float best = -1e30f;
  const Candidate *pick = nullptr;
  for (const Candidate &c : cands) {
    const Vec3 view = toward - c.at;
    const float lv = length(view);
    const float facing = lv > 1e-9f && finite_bits(lv) ? dot(c.dir, view) / lv : 0.0f;
    if (facing > 0.95f || facing <= best) continue;
    best = facing, pick = &c;
  }
  if (!pick) pick = &cands.back();
  out.push_back(make_handle(BlockoutHandle::Blend, 0, pick->at + pick->dir * offset, pick->dir, "blend"));
}

}  // namespace

// A dimension can grow from one edge or symmetrically. Keep the field and limits on the handle
// so the hint, console and pointer gesture use exactly the same parameter.
using BP = BlockoutPiece;
static void dimension(std::vector<BlockoutHandle> &out, const char *name, float BP::*field, Vec3 at, Vec3 dir,
                      float factor = 1, float minimum = kBlockoutMinSize, float maximum = 200, float automatic = 0) {
  if (!(maximum >= minimum) || !finite_bits(at.x) || !finite_bits(at.y) || !finite_bits(at.z)) return;
  auto h = make_handle(BlockoutHandle::Dimension, 0, at, dir, name);
  h.field = field, h.factor = factor, h.minimum = minimum, h.maximum = maximum, h.automatic = automatic;
  out.push_back(h);
}

static void detail_handles(const BP &p, Vec3 lo, Vec3 hi, std::vector<BlockoutHandle> &out) {
  const Vec3 mid = (lo + hi) * 0.5f;
  const float mn = kBlockoutMinSize;
  switch (p.preset) {
    case kPresetColumn:
    case kPresetPilaster: {
      const float r = std::fabs(p.radius);
      const float base = std::max(r, 0.5f * p.base_width), cap = std::max(r, 0.5f * p.capital_width);
      dimension(out, "basewidth", &BP::base_width, {base, 0.5f * p.base_height, mid.z}, {1,0,0}, 2, 2*r);
      dimension(out, "capitalwidth", &BP::capital_width, {cap, hi.y - 0.5f*p.capital_height, mid.z}, {1,0,0}, 2, 2*r);
      dimension(out, "baseheight", &BP::base_height, {-base, p.base_height, mid.z}, {0,1,0}, 1, 0, 0.9f*hi.y - p.capital_height);
      dimension(out, "capitalheight", &BP::capital_height, {-cap, hi.y - p.capital_height, mid.z}, {0,-1,0}, 1, 0, 0.9f*hi.y - p.base_height);
      break;
    }
    case kPresetRailing: {
      const bool loop = p.outline.size() >= 3;
      const float x = loop ? p.outline.front().x : -0.5f*p.length, z = loop ? p.outline.front().y : 0;
      Vec3 a(x,0,z), b = loop ? Vec3(p.outline[1].x,0,p.outline[1].y) : Vec3(-x,0,0);
      const float len = length(b-a);
      if (!(len > mn)) break;
      const Vec3 along = (b-a)*(1.0f/len), side(-along.z,0,along.x);
      const int spaces = (int)std::clamp(std::ceil(len/std::max(mn,p.post_spacing)), 1.0f, 255.0f);
      if (!loop || spaces > 1) {
        Vec3 at = loop ? a + along*(len/spaces) : a;
        dimension(out, "postsize", &BP::post_size, at + Vec3(0,mid.y*0.5f,0) + side*(0.5f*p.post_size), side, 2);
      }
      dimension(out, "railsize", &BP::rail_size, (a+b)*0.5f + Vec3(0,p.rail_height,0) + side*(p.rail_size*0.5f), side, 2);
      dimension(out, "spacing", &BP::post_spacing, a+along*p.post_spacing, along);
      break;
    }
    case kPresetRoof:
      dimension(out, "overhang", &BP::overhang, {hi.x, 0, hi.z}, {1,0,0}, 1, 0, 200-mn);
      dimension(out, "thickness", &BP::thickness, {lo.x, p.thickness, hi.z}, {0,1,0}, 1, p.pitch > 0.0001f ? 0 : mn);
      break;
    case kPresetPortico:
    case kPresetPergola: {
      const bool open = p.preset == kPresetPergola;
      const int n = std::max(2,std::min(64,p.count));
      const float post_limit = std::min(hi.z, open ? hi.x : 2*hi.x/n);
      const float t_limit = open ? std::min(hi.y/1.5f, 2*hi.x/n) : hi.y;
      dimension(out, "postsize", &BP::post_size, {lo.x+p.post_size, mid.y, hi.z}, {1,0,0}, 1, mn, post_limit-mn);
      dimension(out, "thickness", &BP::thickness, {hi.x, hi.y-p.thickness, hi.z}, {0,-1,0}, 1, mn, t_limit-mn);
      break;
    }
    case kPresetSpiral:
      dimension(out, "inner", &BP::inner_radius, {p.inner_radius, 0, 0}, {1,0,0}, 1, 0, 0.95f*hi.x);
      break;
    case kPresetArcade: {
      const float n = (float)std::max(1, std::min(256,p.count));
      const float rise = p.arch_rise > 0 ? p.arch_rise : 0.5f*p.span;
      const float x = lo.x + p.column_width + 0.5f*p.span;
      dimension(out, "span", &BP::span, {hi.x, mid.y, 0}, {1,0,0}, 2/n, mn, (200-(n+1)*p.column_width)/n);
      dimension(out, "columnwidth", &BP::column_width, {lo.x, mid.y, 0}, {-1,0,0}, 2/(n+1), mn, (200-n*p.span)/(n+1));
      dimension(out, "archrise", &BP::arch_rise, {x, p.height+rise, hi.z}, {0,1,0}, 1, mn, 200, rise);
      const float ratio = 0.5f*std::max(mn,p.span)/std::max(mn,rise);
      dimension(out, "archthickness", &BP::arch_thickness, {x, p.height+rise+std::min(p.arch_thickness,0.99f*p.column_width)/ratio, lo.z},
                {0,1,0}, ratio, mn, 0.99f*p.column_width);
      break;
    }
  }
}

/* A preset's handles (round 500): its box's top, and the faces along X and Z or the radius that its main sizes are - what each does is blockout_handle_apply's preset case. */
static void preset_handles(const BlockoutPiece &p, std::vector<BlockoutHandle> &out) {
  using H = BlockoutHandle;
  Vec3 lo, hi;
  blockout_preset_bounds(p, lo, hi);
  const float mx = 0.5f * (lo.x + hi.x), mz = 0.5f * (lo.z + hi.z), my = 0.5f * (lo.y + hi.y);
  auto add = [&](int axis, Vec3 at, Vec3 dir, const char *name) { out.push_back(make_handle(H::Preset, axis, at, dir, name)); };
  const int k = p.preset;
  if (k == kPresetStairsU) {
    const float sign = p.turn_left ? -1.0f : 1.0f;
    const float w = 0.5f * (hi.x - lo.x), run = std::fabs(p.length), x = sign * w;
    const float end = run - blockout_preset_handle_number(p, 4);
    add(1, {x, hi.y, end + 0.25f * w}, {0, 1, 0}, "top");
    add(2, {0, my, run}, {0, 0, 1}, "+z");
    add(4, {x, hi.y, end}, {0, 0, -1}, "upper");
    add(5, {-sign * w * 0.5f, my * 0.5f, run * 0.5f}, {-sign, 0, 0}, "width");
    add(6, {mx, my, hi.z}, {0, 0, 1}, "landing");
    return;
  }
  if (k == kPresetStairsL) {
    const float sign = p.turn_left ? -1.0f : 1.0f;
    const float end = p.turn_left ? lo.x : hi.x;
    const float half = p.turn_left ? hi.x : -lo.x;
    const float start = end - sign * blockout_preset_handle_number(p, 4);
    const float run = hi.z - 2 * half;
    add(1, {end, hi.y, hi.z}, {0, 1, 0}, "top");
    add(2, {0, my, run}, {0, 0, 1}, "+z");
    add(4, {end, hi.y, hi.z - half}, {sign, 0, 0}, "upper");
    add(5, {-sign * half, my * 0.5f, run * 0.5f}, {-sign, 0, 0}, "width");
    add(6, {start, my, hi.z}, {sign, 0, 0}, "landing");
    return;
  }
  add(1, {mx, hi.y, mz}, {0, 1, 0}, "top");
  detail_handles(p, lo, hi, out);
  if (p.outline.size() >= 3 && (k == kPresetRailing || k == kPresetRoof)) return;  // (an outline's sides are its corners', not Length and Span, which it does not read: only the top)
  if (k == kPresetColumn || k == kPresetPilaster || k == kPresetSpiral) add(3, {hi.x, my, mz}, {1, 0, 0}, "side");
  const bool canopy = k == kPresetPortico || k == kPresetPergola;
  if (canopy || k == kPresetBeam || k == kPresetRailing || k == kPresetRoof) {
    add(0, {hi.x, my, mz}, {1, 0, 0}, "+x");
    add(0, {lo.x, my, mz}, {-1, 0, 0}, "-x");
  }
  if (canopy || k == kPresetBeam || k == kPresetRoof || k == kPresetArcade) {
    add(2, {mx, my, hi.z}, {0, 0, 1}, "+z");
    add(2, {mx, my, lo.z}, {0, 0, -1}, "-z");
  }
}

float blockout_preset_handle_number(const BlockoutPiece &p, int axis) {
  const int k = p.preset;
  if (k == kPresetStairsL || k == kPresetStairsU) {
    if (axis == 4) {
      const float run = p.second_run == 0 ? p.length : p.second_run;
      return finite_bits(run) ? std::min(200.0f, std::fabs(run)) : 0.0f;
    }
    if (axis == 5) return p.stair_width;
    if (axis == 6) return p.landing_extra;
  }
  if (axis == 1) {
    switch (k) {
      case kPresetColumn:
      case kPresetPilaster:
      case kPresetPortico:
      case kPresetPergola:
      case kPresetArcade: return p.height;
      case kPresetBeam: return p.size.y;
      case kPresetRailing: return p.rail_height;
      case kPresetRoof: return blockout_roof_ridge(p);
      default: return p.total_height;
    }
  }
  if (axis == 3) return p.radius;
  if (axis == 0) return k == kPresetBeam ? p.size.x : p.length;
  return k == kPresetBeam ? p.size.z : k == kPresetRoof ? p.span : (k == kPresetArcade || k == kPresetPortico || k == kPresetPergola) ? p.depth : p.length;
}

void blockout_handles(const BlockoutPiece &p, Vec3 toward, const RoomGrowth *growth, std::vector<BlockoutHandle> &out) {
  out.clear();
  using H = BlockoutHandle;
  if (p.opening != 0) {
    const float w = std::fabs(finite_or(p.width, 0.0f)) * 0.5f, head = finite_or(p.head, 0.0f), sill = finite_or(p.sill, 0.0f), mid = 0.5f * (head + sill);
    out.push_back(make_handle(H::OpenWidth, 0, {w, mid, 0.0f}, {1, 0, 0}, "+x"));
    out.push_back(make_handle(H::OpenWidth, 0, {-w, mid, 0.0f}, {-1, 0, 0}, "-x"));
    out.push_back(make_handle(H::OpenHead, 1, {0.0f, head, 0.0f}, {0, 1, 0}, "head"));
    out.push_back(make_handle(H::OpenSill, 1, {0.0f, sill, 0.0f}, {0, -1, 0}, "sill"));
    dimension(out, "depth", &BP::depth, {0,mid,p.depth*0.5f}, {0,0,1}, 2, kBlockoutMinSize, 1000);
    if (p.is_styled_window() || (p.is_styled_door() && p.style != kDoorRevolving)) {
      WindowShape frame;
      float limit = 0;
      if (!window_shape(p, frame, &limit)) return;
      dimension(out, "framewidth", &BP::frame_width, {-w+frame.fw, mid, frame.fd*0.5f}, {1,0,0}, 1, kBlockoutMinSize, limit);
      dimension(out, "framedepth", &BP::frame_depth, {w, head, frame.fd*0.5f}, {0,0,1}, 2, kBlockoutMinSize, p.depth);
    }
    return;
  }
  if (p.is_preset()) return preset_handles(p, out);
  const int shape = std::min(7, std::max(0, p.shape));
  const bool room = p.is_room() && growth;
  if (room && shape != 2) {
    Vec3 lo, hi;
    blockout_piece_bounds(p, lo, hi);
    const float x = (lo.x + hi.x)*0.5f + (hi.x-lo.x)*0.2f, z = (lo.z + hi.z)*0.5f;
    dimension(out, "floor", &BP::floor, {x,lo.y-(float)growth->down,z}, {0,-1,0}, growth->floor_local_per_metre > 0 ? (float)(1/growth->floor_local_per_metre) : -1, 0, 1000);
    if (!p.open_top) {
      Vec3 normal(0,1,0);
      if (shape == 3) {
        const float len = std::hypot(hi.y,hi.z);
        if (len > 0) normal = Vec3(0,hi.z/len,hi.y/len);
      }
      const float local = (float)growth->roof_local_per_metre;
      const float offset = local > 0 ? p.ceiling*local : (float)growth->up;
      dimension(out, "ceiling", &BP::ceiling, Vec3(x,shape == 3 ? 0 : hi.y,z)+normal*offset, normal, local > 0 ? 1/local : -1, 0, 1000);
    }
    if (shape == 6) out.push_back(make_handle(H::Thickness, 0, {hi.x+(float)growth->x,0,z}, {1,0,0}, "wall"));
  }
  if (shape == 7) return;  // (a mesh piece is placed with its object, not stretched)
  if (shape == 5) {
    /* An arch: its outer radius at the top of the ring, its depth by the two faces along Z. */
    const float r = std::fabs(finite_or(p.radius, 0.0f)), hh = std::fabs(finite_or(p.height, 0.0f)) * 0.5f;
    const float mid = 0.5f * (r + std::min(r, std::fabs(finite_or(p.inner_radius, 0.0f))));
    dimension(out, "inner", &BP::inner_radius, {0,p.inner_radius,hh}, {0,1,0}, 1, 0, r-kBlockoutMinSize);
    out.push_back(make_handle(H::CylRadius, 0, {0.0f, r, 0.0f}, {0, 1, 0}, "radius"));
    out.push_back(make_handle(H::CylCap, 2, {0.0f, mid, hh}, {0, 0, 1}, "+z"));
    out.push_back(make_handle(H::CylCap, 2, {0.0f, mid, -hh}, {0, 0, -1}, "-z"));
    return;
  }
  if (shape == 6) {
    /* An outline: a point handle on each corner of its top and a "+" in the middle of each side, and the height by the top and the
     * bottom. They lie in the top ring's plane, which a drag keeps. */
    const float hh = std::fabs(finite_or(p.height, 0.0f)) * 0.5f;
    const size_t n = p.outline.size();
    float cx = 0.0f, cz = 0.0f;
    for (size_t i = 0; i < n; i++) {
      const Vec2 q = p.outline[i];
      if (!finite_bits(q.x) || !finite_bits(q.y)) continue;
      cx += q.x / (float)n, cz += q.y / (float)n;
      out.push_back(make_handle(H::OutlinePoint, (int)i, {q.x, hh, q.y}, {0, 1, 0}, ("p" + std::to_string(i)).c_str()));
      const Vec2 b = p.outline[(i + 1) % n];
      if (n < 256 && finite_bits(b.x) && finite_bits(b.y))
        out.push_back(make_handle(H::OutlineAdd, (int)i, {0.5f * (q.x + b.x), hh, 0.5f * (q.y + b.y)}, {0, 1, 0}, ("+" + std::to_string(i)).c_str()));
    }
    out.push_back(make_handle(H::CylCap, 1, {cx, hh, cz}, {0, 1, 0}, "top"));
    out.push_back(make_handle(H::CylCap, 1, {cx, -hh, cz}, {0, -1, 0}, "bottom"));
    return;
  }
  if (shape == 0 || shape == 3 || shape == 4) {
    const Vec3 h(std::fabs(finite_or(p.size.x, 0.0f)) * 0.5f, std::fabs(finite_or(p.size.y, 0.0f)) * 0.5f, std::fabs(finite_or(p.size.z, 0.0f)) * 0.5f);
    static const char *const names[6] = {"+x", "-x", "+y", "-y", "+z", "-z"};
    for (int k = 0; k < 6; k++) {
      const int axis = k / 2;
      const float s = (k & 1) ? -1.0f : 1.0f;
      const float half = axis == 0 ? h.x : axis == 1 ? h.y : h.z;
      out.push_back(make_handle(H::BoxFace, axis, along_axis(axis, s * half), along_axis(axis, s), names[k]));
    }
    add_blend_handle(p, toward, out);
    if (!room) return;
    /* The wall nearest the viewer: its outer face's middle. */
    float best = 1e30f;
    Vec3 at(0.0f), dir(1.0f, 0.0f, 0.0f);
    for (int k = 0; k < 4; k++) {
      const int axis = k < 2 ? 0 : 2;
      const float s = (k & 1) ? -1.0f : 1.0f;
      const double g = axis == 0 ? growth->x : growth->z;
      const Vec3 a = along_axis(axis, s * ((axis == 0 ? h.x : h.z) + (float)g)), d = along_axis(axis, s);
      const float dist = length(toward - a);
      if (dist < best) best = dist, at = a, dir = d;
    }
    out.push_back(make_handle(H::Thickness, dir.x != 0.0f ? 0 : 2, at, dir, "wall"));
    return;
  }
  const float r = std::fabs(finite_or(p.radius, 0.0f));
  if (shape == 1) {
    const float hh = std::fabs(finite_or(p.height, 0.0f)) * 0.5f;
    out.push_back(make_handle(H::CylCap, 1, {0.0f, hh, 0.0f}, {0, 1, 0}, "top"));
    out.push_back(make_handle(H::CylCap, 1, {0.0f, -hh, 0.0f}, {0, -1, 0}, "bottom"));
    /* On the silhouette - square to the view - so the handle's line is never the viewer's own: the mouse can always pull it. */
    const Vec3 ft = flat_toward(toward), d(-ft.z, 0.0f, ft.x);
    out.push_back(make_handle(H::CylRadius, 0, d * r, d, "side"));
    if (room) out.push_back(make_handle(H::Thickness, 0, d * (r + (float)growth->x), d, "wall"));
    add_blend_handle(p, toward, out);
    return;
  }
  /* A direction square to the view (the sphere's silhouette), turned about Y; about X when the viewer is straight above or below. */
  Vec3 d = cross(toward, Vec3(0.0f, 1.0f, 0.0f));
  if (!(length(d) > 1e-4f * std::max(1e-6f, length(toward)))) d = cross(toward, Vec3(1.0f, 0.0f, 0.0f));
  const float l = length(d);
  d = l > 1e-6f && finite_bits(l) ? d * (1.0f / l) : Vec3(1.0f, 0.0f, 0.0f);
  out.push_back(make_handle(H::SphereRadius, 0, d * r, d, "radius"));
  if (room) {
    const Vec3 ext((float)growth->x*d.x, (float)growth->up*d.y, (float)growth->z*d.z);
    out.push_back(make_handle(H::Thickness, 0, -d*r-ext, -d, "wall"));
  }
  add_blend_handle(p, toward, out);
}

/* A preset's handle moved `delta` along its way (round 500). The top is the piece's main height (a roof's: its Ridge Height, which sets Pitch); a face along X or Z its length, width or
 * span (the opposite face stays, so the origin moves half way; with `both` they move together); "side" its radius. Returns the origin's move. */
static Vec3 preset_handle_apply(BlockoutPiece &p, const BlockoutPiece &before, const BlockoutHandle &h, float delta, bool both) {
  const int k = before.preset;
  auto grown = [&](float was, float d) { return std::min(200.0f, std::max(kBlockoutMinSize, std::fabs(was) + d)); };
  if ((k == kPresetStairsL || k == kPresetStairsU) && h.axis != 1) {
    // The foot stays fixed. Only the width grows about its centre.
    const float upper = blockout_preset_handle_number(before, 4);
    if (h.axis == 2) {
      p.length = grown(before.length, delta);
      if (before.second_run == 0 && p.length != before.length) p.second_run = upper;
    }
    if (h.axis == 4 && delta != 0) p.second_run = grown(upper, delta);
    if (h.axis == 5) p.stair_width = grown(before.stair_width, 2 * delta);
    if (h.axis == 6) p.landing_extra = std::min(200.0f, std::max(0.0f, before.landing_extra + delta));
    return Vec3(0.0f);
  }
  if (h.axis == 1) {
    switch (k) {
      case kPresetColumn:
      case kPresetPilaster:
      case kPresetPortico:
      case kPresetPergola:
      case kPresetArcade: p.height = grown(before.height, delta); break;
      case kPresetBeam: p.size.y = grown(before.size.y, delta); break;
      case kPresetRailing: p.rail_height = grown(before.rail_height, delta); break;
      case kPresetRoof: blockout_roof_set_ridge(p, std::max(0.0f, blockout_roof_ridge(before) + delta)); break;
      default: p.total_height = grown(before.total_height, delta); break;
    }
    return Vec3(0.0f);
  }
  if (h.axis == 3) {
    p.radius = grown(before.radius, delta);
    if (k == kPresetSpiral && p.inner_radius >= p.radius) p.inner_radius = std::max(0.0f, p.radius - kBlockoutMinSize);
    return Vec3(0.0f);
  }
  const float step = both ? 2.0f * delta : delta;
  float *field = nullptr;
  float was = 0.0f;
  if (h.axis == 0) field = k == kPresetBeam ? &p.size.x : &p.length, was = k == kPresetBeam ? before.size.x : before.length;
  else if (k == kPresetBeam) field = &p.size.z, was = before.size.z;
  else if (k == kPresetRoof) field = &p.span, was = before.span;
  else if (k == kPresetArcade || k == kPresetPortico || k == kPresetPergola) field = &p.depth, was = before.depth;
  else field = &p.length, was = before.length;  // (stairs: the run, from the start the piece's origin stands on)
  const float now = grown(was, step);
  *field = now;
  if (both || k == kPresetStairsL || k == kPresetStairsU) return Vec3(0.0f);
  return h.dir * (0.5f * (now - std::fabs(was)));
}

Vec3 blockout_handle_apply(BlockoutPiece &p, const BlockoutPiece &before, const BlockoutHandle &h, float delta, bool both, float to_blockout_scale) {
  p = before;
  if (!finite_bits(delta)) return Vec3(0.0f);
  const float k = both ? 2.0f : 1.0f;
  /* A size moved by k * delta, stopped at the smallest allowed; the delta that was really made follows from it. */
  auto stretch = [&](float &size, float was) {
    const float now = std::max(kBlockoutMinSize, was + k * delta);
    size = now;
    return (now - was) / k;
  };
  switch (h.kind) {
    case BlockoutHandle::BoxFace: {
      const float eff = stretch(p.size[h.axis], std::fabs(before.size[h.axis]));
      return both ? Vec3(0.0f) : h.dir * (eff * 0.5f);
    }
    case BlockoutHandle::CylCap: {
      const float eff = stretch(p.height, std::fabs(before.height));
      return both ? Vec3(0.0f) : h.dir * (eff * 0.5f);
    }
    case BlockoutHandle::CylRadius:
    case BlockoutHandle::SphereRadius:
      p.radius = std::max(kBlockoutMinSize, std::fabs(before.radius) + delta);  // (the centre stays: both sides move)
      return Vec3(0.0f);
    case BlockoutHandle::Thickness:
      p.wall = std::min(1000.0f, std::max(0.0f, safe_thickness(before.wall) + delta * (finite_bits(to_blockout_scale) ? to_blockout_scale : 1.0f)));
      return Vec3(0.0f);
    case BlockoutHandle::Blend: {
      /* In the Blockout's space, like the radius itself: the delta (own units along the handle) times the way's scale there. */
      const float was = finite_bits(before.blend) ? std::max(0.0f, before.blend) : 0.0f;
      p.blend = std::min(100.0f, std::max(0.0f, was + delta * (finite_bits(to_blockout_scale) ? to_blockout_scale : 1.0f)));
      return Vec3(0.0f);
    }
    case BlockoutHandle::OpenWidth:
      p.width = std::max(kBlockoutMinSize, std::fabs(before.width) + 2.0f * delta);  // (both ends: the opening stays centred)
      return Vec3(0.0f);
    case BlockoutHandle::OpenHead:
      p.head = std::max(before.sill + kBlockoutMinSize, before.head + delta);
      return Vec3(0.0f);
    case BlockoutHandle::OpenSill:
      p.sill = std::min(before.head - kBlockoutMinSize, std::max(0.0f, before.sill - delta));  // (the handle points down)
      return Vec3(0.0f);
    case BlockoutHandle::Dimension: {
      if (!h.field || delta == 0) return Vec3(0.0f);
      const float was = before.*h.field;
      const bool shell = (h.field == &BP::floor || h.field == &BP::ceiling) && h.factor < 0;
      const float scale = shell && finite_bits(to_blockout_scale) ? to_blockout_scale : 1;
      const float start = was == 0 ? h.automatic : was;
      p.*h.field = std::clamp(start + std::fabs(h.factor) * delta * scale, h.minimum, h.maximum);
      return Vec3(0.0f);
    }
    case BlockoutHandle::Preset: return preset_handle_apply(p, before, h, delta, both);
    case BlockoutHandle::OutlinePoint:  // (these move in a plane: blockout_outline_move / _insert)
    case BlockoutHandle::OutlineAdd:
      return Vec3(0.0f);
  }
  return Vec3(0.0f);
}

/* ===================================================================== */
/* Materials, UVs and shading of the result (round 482)                   */
/* ===================================================================== */

int blockout_face_class(const blockout::Piece &piece, uint32_t side) {
  if (blockout_id_generated(piece.id) && window_part(piece.id) != 0 && side != blockout::kSideBlend)  // (part 0: a plain opening's copy, round 546 - a plain piece)
    return window_part(piece.id) & 0x40 ? blockout_preset_face_class(piece, side) : window_face_class(piece, side);
  const bool plain = !piece.room || side == blockout::kSideBlend;  // (a blend only comes from a piece that is no room)
  if (plain) return piece.op == blockout::Op::Add ? kClassSolid : kClassCut;
  switch (blockout::side_class(piece, side)) {
    case blockout::SideClass::Floor: return kClassFloor;
    case blockout::SideClass::Wall: return kClassWalls;
    case blockout::SideClass::Ceiling: return kClassCeiling;
    case blockout::SideClass::Outside: return kClassOutside;
    case blockout::SideClass::Cut: return kClassCut;
  }
  return kClassOutside;
}

namespace {

struct TextureTransform {
  const BlockoutSurface::Piece *piece;
  double cs, sn;

  explicit TextureTransform(const BlockoutSurface::Piece *p) : piece(p) {
    const double rad = p ? (double)p->rotation * 3.14159265358979323846 / 180.0 : 0.0;
    cs = std::cos(rad);
    sn = std::sin(rad);
  }

  Vec2 apply(double u, double v) const {
    if (piece && piece->rotation != 0.0f) {
      const double ru = u * cs - v * sn, rv = u * sn + v * cs;
      u = ru, v = rv;
    }
    if (piece) u += piece->offset_u, v += piece->offset_v;
    return Vec2((float)u, (float)v);
  }
};

// A hemisphere has one polar chart on each curved skin. The input ring at
// the equator fixes its origin even if the dome has a hole or a custom height.
struct DomeProjection {
  Mat4 local;
  double rim, direction, height, radius, x_scale, z_scale;
  bool enabled = false;

  void init(const blockout::Piece &p, const BlockoutSurface::Piece *sp, bool stacked) {
    if (stacked || blockout_id_generated(p.id) || !(p.radius > 0.0f)) return;
    const Mesh *profile = nullptr;
    if (p.shape == blockout::Shape::Sphere && p.room_stack && !p.room_stack->parts.empty()) {
      profile = p.room_stack->parts.front().mesh.get();
    } else if (p.shape == blockout::Shape::Mesh && sp && !sp->mesh_reference) {
      // A cut solid becomes a mesh operand. Check the generator's pole,
      // bands and end cap before interpreting its vertices as a profile.
      profile = p.mesh.get();
      if (!profile || profile->face_count() != (size_t)p.segments * p.rings + 1 ||
          profile->vert_count() != (size_t)p.segments * p.rings + 1 ||
          profile->positions.front().x != 0 || profile->positions.front().z != 0) return;
    }
    if (!profile || profile->positions.empty()) return;
    const Vec3 top = profile->positions.front(), bottom = profile->positions.back();
    radius = p.radius;
    if (std::fabs(std::hypot((double)bottom.x, bottom.z) - radius) > radius * 1e-5) return;
    rim = bottom.y;
    direction = top.y > rim ? 1.0 : -1.0;
    const double opening = std::hypot((double)top.x, top.z) / radius;
    if (!(opening < 1.0)) return;
    height = std::fabs(top.y - rim) / std::sqrt(1.0 - opening * opening);
    x_scale = length(p.to_blockout.dir({1,0,0}));
    z_scale = length(p.to_blockout.dir({0,0,1}));
    if (!(height > 0 && x_scale > 0 && z_scale > 0)) return;
    local = p.to_blockout.inverse();
    enabled = true;
  }

  bool project(Mesh &mesh, size_t face, uint32_t side, double scale, const BlockoutSurface::Piece *sp,
               const Mat4 *section_inverse, bool &smooth) const {
    if (!enabled || side == blockout::kSideBlend) return false;
    const bool outside = side == blockout::kSideRoomClass + (uint32_t)blockout::SideClass::Outside;
    if (side >= blockout::kSideRoomClass && !outside &&
        side != blockout::kSideRoomClass + (uint32_t)blockout::SideClass::Wall) return false;
    const auto point = [&](uint32_t c) {
      const Vec3 p = mesh.positions[mesh.corner_verts[c]];
      return local.point(section_inverse ? section_inverse->point(p) : p);
    };
    const uint32_t first = mesh.face_offsets[face], last = mesh.face_offsets[face + 1];
    double low = std::numeric_limits<double>::max(), high = -low;
    for (uint32_t c = first; c < last; ++c) {
      const double y = direction * (point(c).y - rim);
      low = std::min(low, y);
      high = std::max(high, y);
    }
    // Keep the floor, aperture lip and vertical edge of the slab planar.
    const double tolerance = height * 1e-5;
    if (high <= tolerance || high - low <= tolerance) {
      smooth = false;
      return false;
    }
    const TextureTransform texture(sp);
    for (uint32_t c = first; c < last; ++c) {
      const Vec3 p = point(c);
      // The field mesh can assign adjacent faces to different skins near
      // a lip. Derive the local radius at the shared point, so both faces
      // agree even when their source labels differ.
      const double radial = std::hypot((double)p.x, p.z);
      const double vertical = std::max(0.0, direction * (p.y - rim) * radius / height);
      const double factor = radial > 1e-8 ? std::atan2(radial, vertical) * std::hypot(radial, vertical) / radial : 1.0;
      mesh.uvs[c] = texture.apply(-p.x * x_scale * factor / scale, -direction * p.z * z_scale * factor / scale);
    }
    smooth = true;
    return true;
  }
};

/* The texture coordinates of a face's corners, on the face's own plane: the basis comes from the face's unit normal alone, so metres over the
 * scale are the coordinates on any flat face - square to the axes or turned, a ramp's slope too - and the faces on opposite sides of a wall
 * each read the way the Cube's faces do. It is a pure function of the face's own corners, its piece's offset and the scale, so a face that kept
 * its corners keeps its UVs to the bit. A normal within 1e-6 of an axis in cosine (about 0.08 degrees) is that axis exactly, so two faces of
 * different pieces on one axis plane get the same basis and agree at shared corners (a turned plane only to rounding). A face within about 2.6
 * degrees of horizontal (|n.y| > 0.999) takes the top / bottom basis: on a nearly flat ramp the texture turns there, a seam at that angle. A
 * face of a blended join is not flat: it is projected on its own average plane, and where it meets a neighbour of another plane the texture has
 * a seam - accepted. */
void project_face(Mesh &mesh, size_t f, double scale, const BlockoutSurface::Piece *piece,
                  const Mat4 *section_inverse = nullptr, bool mirrored = false) {
  auto point = [&](uint32_t corner) {
    const Vec3 p = mesh.positions[mesh.corner_verts[corner]];
    return section_inverse ? section_inverse->point(p) : p;
  };
  const uint32_t first = mesh.face_offsets[f], last = mesh.face_offsets[f + 1];
  double n[3] = {0, 0, 0};  // Newell's normal: right for n-gons with many corners
  for (uint32_t c = first; c < last; c++) {
    const Vec3 p = point(c), q = point(c + 1 < last ? c + 1 : first);
    n[0] += ((double)p.y - q.y) * ((double)p.z + q.z);
    n[1] += ((double)p.z - q.z) * ((double)p.x + q.x);
    n[2] += ((double)p.x - q.x) * ((double)p.y + q.y);
  }
  // append_mesh reverses winding under a mirror. Restore the original projection axes.
  if (mirrored) for (auto &v : n) v = -v;
  const double len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
  if (!(len > 0.0) || !std::isfinite(len)) n[0] = 0, n[1] = 1, n[2] = 0;  // (a face of no area: any plane)
  else n[0] /= len, n[1] /= len, n[2] /= len;
  for (int a = 0; a < 3; a++)
    if (std::fabs(n[a]) > 1.0 - 1e-6) {  // (snapped: an exact axis)
      const double sign = n[a] < 0 ? -1.0 : 1.0;
      n[0] = n[1] = n[2] = 0.0, n[a] = sign;
      break;
    }
  /* The directions U and V grow along are the engine's Cube primitive's on each of its six faces (primitives::cube, UvKind::CubeCross), so a texture
   * reads the same way on a Blockout wall as on a cube beside it: on a face that stands up, U along up x normal and V up; on one that looks up or
   * down, U along -X and V along -Z (up) or +Z (down). (The Cube's top and bottom are mirrored against its sides by the cross product; matched anyway.) */
  const bool vertical = std::fabs(n[1]) > 0.999;
  double u_axis[3], v_axis[3];
  if (vertical) {
    const double d = -n[0];  // (-X taken into the face's plane)
    u_axis[0] = -1.0 - n[0] * d, u_axis[1] = -n[1] * d, u_axis[2] = -n[2] * d;
  }
  else u_axis[0] = n[2], u_axis[1] = 0.0, u_axis[2] = -n[0];  // (up x normal)
  const double ul = std::sqrt(u_axis[0] * u_axis[0] + u_axis[1] * u_axis[1] + u_axis[2] * u_axis[2]);
  for (double &x : u_axis) x /= ul > 0.0 ? ul : 1.0;
  if (vertical) {  // (V = U x normal)
    v_axis[0] = u_axis[1] * n[2] - u_axis[2] * n[1], v_axis[1] = u_axis[2] * n[0] - u_axis[0] * n[2], v_axis[2] = u_axis[0] * n[1] - u_axis[1] * n[0];
  }
  else {  // (V = normal x U: up)
    v_axis[0] = n[1] * u_axis[2] - n[2] * u_axis[1], v_axis[1] = n[2] * u_axis[0] - n[0] * u_axis[2], v_axis[2] = n[0] * u_axis[1] - n[1] * u_axis[0];
  }
  const TextureTransform texture(piece);
  for (uint32_t c = first; c < last; c++) {
    const Vec3 p = point(c);
    double u = ((double)p.x * u_axis[0] + (double)p.y * u_axis[1] + (double)p.z * u_axis[2]) / scale;
    double v = ((double)p.x * v_axis[0] + (double)p.y * v_axis[1] + (double)p.z * v_axis[2]) / scale;
    mesh.uvs[c] = texture.apply(u, v);
  }
}

// Each source rectangle owns four corner samples per channel. Its two triangles may
// disappear into one Field face only when they describe the same affine chart.
struct BoxChannel {
  Vec4 samples[4];
  unsigned seen = 0;
  bool valid = true;

  void record(int corner, Vec4 value) {
    for (int i = 0; i < 4; ++i)
      if (!finite_bits(value[i]) || ((seen & (1u << corner)) && samples[corner][i] != value[i])) valid = false;
    samples[corner] = value;
    seen |= 1u << corner;
  }

  bool affine() const {
    if (!valid || seen != 15) return false;
    for (int i = 0; i < 4; ++i) {
      const double a = samples[0][i], b = samples[1][i], c = samples[2][i], d = samples[3][i];
      // Two float significands span at most 53 bits here, so neither sum can hide a seam by rounding.
      double largest = 0, smallest = std::numeric_limits<double>::max();
      for (double x : {a, b, c, d}) {
        largest = std::max(largest, std::fabs(x));
        if (x != 0) smallest = std::min(smallest, std::fabs(x));
      }
      if (largest / double(1u << 27) > smallest || a + d != b + c) return false;
    }
    return true;
  }

  Vec4 at(double u, double v) const {
    Vec4 result;
    for (int i = 0; i < 4; ++i) {
      const double bottom = (1 - u) * samples[0][i] + u * samples[1][i];
      const double top = (1 - u) * samples[2][i] + u * samples[3][i];
      result[i] = (float)((1 - v) * bottom + v * top);
    }
    return result;
  }
};

struct BoxSide {
  BoxChannel uv, paint;
  unsigned masks[2] = {};
  int count = 0;

  bool complete() const {
    if (count == 1) return masks[0] == 15;
    if (count != 2 || (masks[0] | masks[1]) != 15) return false;
    const unsigned shared = masks[0] & masks[1];
    return shared == 6 || shared == 9;  // the triangles share a diagonal
  }
};

struct FieldBox {
  Vec3 lo, hi;
  BoxSide sides[6];
  const ColorAttribute *color = nullptr;

  int side_of(const Vec3 *points, size_t n) const {
    int found = -1;
    for (int side = 0; side < 6; ++side) {
      const int a = side / 2;
      const float plane = (side % 2 ? hi : lo)[a];
      bool on = true;
      for (size_t i = 0; i < n && on; ++i) on = points[i][a] == plane;
      if (!on) continue;
      if (found >= 0) return -1;
      found = side;
    }
    return found;
  }

  bool read_face(const Mesh &m, size_t f, const Vec3 *positions) {
    const size_t n = m.face_size(f);
    if (n != 3 && n != 4) return false;
    Vec3 p[4];
    const uint32_t start = m.face_offsets[f];
    for (size_t i = 0; i < n; ++i) {
      const uint32_t v = m.corner_verts[start + i];
      if (v >= 8) return false;
      p[i] = positions[v];
    }
    const int side = side_of(p, n);
    if (side < 0 || sides[side].count == 2) return false;
    BoxSide &chart = sides[side];
    const int u = (side / 2 + 1) % 3, v = (side / 2 + 2) % 3;
    unsigned mask = 0;
    int corners[4];
    for (size_t i = 0; i < n; ++i) {
      if ((p[i][u] != lo[u] && p[i][u] != hi[u]) || (p[i][v] != lo[v] && p[i][v] != hi[v])) return false;
      const int k = (p[i][u] == hi[u]) + 2 * (p[i][v] == hi[v]);
      if (mask & (1u << k)) return false;
      mask |= 1u << k;
      corners[i] = k;
      if (m.has_uvs()) chart.uv.record(k, Vec4(m.uvs[start + i].x, m.uvs[start + i].y, 0, 0));
      if (color) chart.paint.record(k, color->rgba[start + i]);
    }
    if (n == 4 && ((corners[0] ^ corners[2]) != 3 || (corners[1] ^ corners[3]) != 3)) return false;
    chart.masks[chart.count++] = mask;
    return true;
  }

  bool read(const blockout::Piece &piece) {
    if (!piece.mesh) return false;
    const Mesh &m = *piece.mesh;
    if (m.positions.size() != 8 || m.face_count() < 6 || m.face_count() > 12) return false;
    color = m.render_colors();
    if (color && color->domain != ColorAttribute::Domain::Corner) color = nullptr;
    if (!color && !m.has_uvs()) return false;
    Vec3 points[8];
    for (int i = 0; i < 8; ++i) {
      for (int a = 0; a < 3; ++a) {
        const Mat4 &t = piece.to_blockout;
        const Vec3 p = m.positions[i];
        const double placed = (double)t.at(a, 0) * p.x + (double)t.at(a, 1) * p.y +
                              (double)t.at(a, 2) * p.z + t.at(a, 3);
        const float x = (float)placed;
        if (!finite_bits(x) || (double)x != placed) return false;
        points[i][a] = x;
        lo[a] = i ? std::min(lo[a], x) : x;
        hi[a] = i ? std::max(hi[a], x) : x;
      }
    }
    for (int a = 0; a < 3; ++a)
      if (lo[a] == hi[a]) return false;
    for (size_t f = 0; f < m.face_count(); ++f)
      if (!read_face(m, f, points)) return false;
    return std::all_of(std::begin(sides), std::end(sides), [](const BoxSide &s) { return s.complete(); });
  }

  void transfer(Mesh &m, size_t f, bool allow_color, bool allow_uv, std::vector<Vec3> &points) const {
    points.clear();
    for (uint32_t c = m.face_offsets[f]; c < m.face_offsets[f + 1]; ++c) {
      const Vec3 p = m.positions[m.corner_verts[c]];
      for (int a = 0; a < 3; ++a)
        if (!(p[a] >= lo[a] && p[a] <= hi[a])) return;
      points.push_back(p);
    }
    const int side = side_of(points.data(), points.size());
    if (side < 0) return;
    const BoxSide &chart = sides[side];
    const bool uv = allow_uv && chart.uv.affine(), paint = allow_color && color && chart.paint.affine();
    if (!uv && !paint) return;
    if (paint && m.render_color < 0) {
      m.color_attributes.push_back(m.make_color(color->name, ColorAttribute::Domain::Corner, Vec4(1, 1, 1, 1)));
      m.active_color = m.render_color = (int)m.color_attributes.size() - 1;
    }
    const int a = (side / 2 + 1) % 3, b = (side / 2 + 2) % 3;
    for (size_t i = 0; i < points.size(); ++i) {
      const double u = ((double)points[i][a] - lo[a]) / ((double)hi[a] - lo[a]);
      const double v = ((double)points[i][b] - lo[b]) / ((double)hi[b] - lo[b]);
      const size_t c = m.face_offsets[f] + i;
      if (uv) {
        const Vec4 value = chart.uv.at(u, v);
        m.uvs[c] = Vec2(value.x, value.y);
      }
      if (paint) m.color_attributes[(size_t)m.render_color].rgba[c] = chart.paint.at(u, v);
    }
  }
};

float override_scale(const BlockoutSurface::Piece &sp, int cls, uint32_t side) {
  const auto it = side_at(sp.face_surfaces,side);
  if (it != sp.face_surfaces.end() && it->side == side && it->scale > 0) return it->scale;
  return sp.class_scale[cls] > 0 ? sp.class_scale[cls] : sp.texture_scale;
}

void transfer_field_boxes(Mesh &mesh, const blockout::Faces &faces, const std::vector<blockout::Piece> &pieces,
                          const BlockoutSurface &surface) {
  if (surface.pieces.size() != pieces.size() || faces.flat.size() != mesh.face_count()) return;
  struct Source { FieldBox box; blockout::Faces::FieldOperand range; };
  std::vector<Source> sources;
  const std::string *color_name = nullptr;
  bool allow_color = mesh.color_attributes.empty();
  for (const auto &r : faces.field_operands) {
    if (r.piece >= pieces.size() || r.first > mesh.face_count() || r.count > mesh.face_count() - r.first) continue;
    const auto &sp = surface.pieces[r.piece];
    if (!sp.mesh_reference || sp.id != pieces[r.piece].id) continue;
    Source s{{}, r};
    if (!s.box.read(pieces[r.piece])) continue;
    if (s.box.color) {
      if (color_name && *color_name != s.box.color->name) allow_color = false;
      color_name = &s.box.color->name;
    }
    sources.push_back(std::move(s));
  }
  std::vector<Vec3> points;
  for (const Source &s : sources)
    for (size_t f = s.range.first; f < s.range.first + s.range.count; ++f)
      if (faces.flat[f] && faces.piece[f] == pieces[s.range.piece].id) {
        const int cls = blockout_face_class(pieces[s.range.piece],faces.side[f]);
        const bool keep_uv = surface.class_scale[cls] <= 0 && override_scale(surface.pieces[s.range.piece],cls,faces.side[f]) <= 0;
        s.box.transfer(mesh, f, allow_color, keep_uv, points);
      }
}

/* Whether a face on this side of the piece is one of a curved surface (a cylinder's side, a sphere, an arch's two curves): those shade smooth. */
bool curved_side(const blockout::Piece &p, uint32_t side) {
  if (side == blockout::kSideBlend) return false;
  const uint32_t base = side >= blockout::kSideShell ? side - blockout::kSideShell : side;
  switch (p.shape) {
    case blockout::Shape::Sphere: return true;
    case blockout::Shape::Cylinder: return base == 0;
    case blockout::Shape::Arch: return base == 0 || base == 1;
    default: return false;
  }
}

}  // namespace

std::vector<std::string> blockout_finish_mesh(Mesh &mesh, const blockout::Faces &faces, const std::vector<blockout::Piece> &pieces, const BlockoutSurface &surface) {
  const size_t count = mesh.face_count();
  const bool named = faces.piece.size() == count && faces.side.size() == count;
  const bool own = surface.pieces.size() == pieces.size();  // (the surface's pieces are the snapshot's, in its order)
  std::unordered_map<uint64_t, size_t> index;
  for (size_t i = 0; i < pieces.size(); i++) index.emplace(pieces[i].id, i);
  // Preserve existing class slot order, then append assigned sides in piece and side order.
  const size_t classes = (size_t)kBlockoutClasses * (1 + (own ? pieces.size() : 0));
  std::vector<size_t> first;
  std::vector<const std::string *> paths;
  if (own) for (const auto &sp : surface.pieces) {
    first.push_back(classes+paths.size());
    for (const auto &face : sp.face_surfaces) paths.push_back(&face.material);
  }
  const size_t candidates = classes+paths.size();
  std::vector<uint8_t> used(candidates, 0);
  std::vector<uint32_t> face_candidate(count, (uint32_t)kClassOutside);
  mesh.uvs.assign(mesh.corner_verts.size(), Vec2(0.0f, 0.0f));
  const double scale = surface.scale > 0.0f ? (double)surface.scale : 1.0;
  // Section transforms are carriers, not edits to the original wall's texture coordinates.
  const blockout::Section *previous = nullptr;
  Mat4 inverse;
  bool mirrored = false;
  std::vector<DomeProjection> domes(pieces.size());
  for (size_t i = 0; i < pieces.size(); ++i)
    domes[i].init(pieces[i], own ? &surface.pieces[i] : nullptr, blockout_piece_stacked(surface, i, pieces[i]));
  std::vector<int8_t> dome_shading(count, -1);
  for (size_t f = 0; f < count; f++) {
    const auto at = named ? index.find(faces.piece[f]) : index.end();
    const BlockoutSurface::Piece *sp = own && at != index.end() ? &surface.pieces[at->second] : nullptr;
    float tile_scale = 0;
    if (at != index.end()) {
      const int cls = blockout_face_class(pieces[at->second], faces.side[f]);
      const bool overridden = sp && !sp->materials[cls].empty();
      face_candidate[f] = overridden ? (uint32_t)(kBlockoutClasses * (1 + at->second) + (size_t)cls) : (uint32_t)cls;
      if (sp) {
        const auto face = side_at(sp->face_surfaces,faces.side[f]);
        if (face != sp->face_surfaces.end() && face->side == faces.side[f] && !face->material.empty())
          face_candidate[f] = (uint32_t)(first[at->second]+(size_t)(face-sp->face_surfaces.begin()));
        tile_scale = override_scale(*sp,cls,faces.side[f]);
      }
      if (!(tile_scale > 0)) tile_scale = surface.class_scale[cls];
    }
    used[face_candidate[f]] = 1;
    const auto *section = at == index.end() ? nullptr : pieces[at->second].section.get();
    if (section && section != previous) {
      const Mat4 &frame = section->frame;
      inverse = frame.inverse();
      mirrored = dot(frame.dir({1,0,0}), cross(frame.dir({0,1,0}), frame.dir({0,0,1}))) < 0;
      previous = section;
    }
    const double effective_scale = tile_scale > 0 ? tile_scale : scale;
    if (at != index.end() && domes[at->second].enabled) {
      bool smooth = false;
      const bool projected = domes[at->second].project(mesh, f, faces.side[f], effective_scale, sp,
                                                       section ? &inverse : nullptr, smooth);
      dome_shading[f] = smooth;
      if (projected) continue;
    }
    project_face(mesh, f, effective_scale, sp, section ? &inverse : nullptr, section && mirrored);
  }
  if (named) transfer_field_boxes(mesh, faces, pieces, surface);
  auto path_of = [&](size_t cand) -> const std::string & {
    if (cand < (size_t)kBlockoutClasses) return surface.materials[cand];
    if (cand >= classes) return *paths[cand-classes];
    return surface.pieces[cand / kBlockoutClasses - 1].materials[cand % kBlockoutClasses];
  };
  std::vector<std::string> slots;
  std::unordered_map<std::string,int32_t> slot_index;
  std::vector<int32_t> slot_of(candidates, 0);
  for (size_t cand = 0; cand < candidates; cand++) {
    if (!used[cand]) continue;
    const std::string &path = path_of(cand);
    const auto inserted = slot_index.emplace(path,(int32_t)slots.size());
    slot_of[cand] = inserted.first->second;
    if (inserted.second) slots.push_back(path);
  }
  mesh.face_material.assign(count, 0);
  for (size_t f = 0; f < count; f++) mesh.face_material[f] = slot_of[face_candidate[f]];
  /* Smooth by angle (40 degrees) for the faces that are not flat - a blended join, a curved side - and flat for every other face, whatever
   * angle it meets its neighbour at (a 30 degree ramp does not shade into its floor). */
  mesh.smooth = true, mesh.smooth_angle = 40.0f;
  mesh.face_smooth.assign(count, 0);
  for (size_t f = 0; f < count && named; f++) {
    const auto at = index.find(faces.piece[f]);
    if (dome_shading[f] >= 0) {
      mesh.face_smooth[f] = (uint8_t)dome_shading[f];
      continue;
    }
    const bool flat = f < faces.flat.size() ? faces.flat[f] != 0 : true;
    mesh.face_smooth[f] = !flat || faces.side[f] == blockout::kSideBlend || (at != index.end() && curved_side(pieces[at->second], faces.side[f])) ||
                          (at != index.end() && blockout_piece_stacked(surface, at->second, pieces[at->second]));  // (round 514: a stacked piece shades by angle - not one whose stack was refused)
  }
  mesh.touch();
  blockout_transitions(mesh,faces,surface);
  return slots;
}

/* ===================================================================== */
/* A door's leaf as an object (round 515, task 0497, ADR 0136)            */
/* ===================================================================== */

void BlockoutLeaf::reflect(Reflector &r) {
  if (r.inspector()) {
    /* The Inspector shows the opening's own numbers here (editing them edits the opening): the part has none of its own to edit. The note above them, and the opening they belong to, is
     * drawn by the editor (draw_blockout_leaf_extras). */
    const GameObject *door_object = owner ? owner->parent : nullptr;
    BlockoutPiece *door_piece = door_object ? door_object->get<BlockoutPiece>() : nullptr;
    if (!door_piece || !door_piece->is_styled_opening()) return;
    if (kind == kPartKindFrame) {
      r.field("Frame Width", door_piece->frame_width, 0.005f, kBlockoutMinSize, 1000.0f);
      r.help("The opening's Frame Width: the frame's width round the light. Changing it makes the frame again; the modifiers on this object stay.");
      r.field("Frame Depth", door_piece->frame_depth, 0.005f, kBlockoutMinSize, 1000.0f);
      r.help("The opening's Frame Depth: how deep the frame stands, centred in the opening's Depth. Changing it makes the frame again; the modifiers on this object stay.");
      return;
    }
    if (kind == kPartKindGlass) return;
    if (!door_piece->is_styled_door()) return;
    r.field("Open Amount", door_piece->open_amount, 0.01f, 0.0f, 1.0f);
    r.help("The door's Open Amount: 0 closed to 1 open. Turning this leaf with the Rotate tool writes the angle here; typing it here turns the leaf.");
    if (door_piece->style == kDoorSingle || door_piece->style == kDoorArched) {
      r.enumeration("Hinge Side", door_piece->hinge_side, kBlockoutSideNames, 2);
      r.help("The door's Hinge Side: which jamb the leaf hangs on. Changing it makes the leaf again on the other jamb.");
    }
    return;
  }
  r.field("Index", index, 0, 255);
  r.field("Kind", kind, 0, 2);
  r.field("Copy", copy, 0, 65535);
  r.text("Made From", made_from);
  r.field("Open Seen", open_seen, 0.01f, 0.0f, 1.0f);
  r.text("Door", door);
  r.text("Made By", made_by);
  r.text("Material", material);
  r.field("Hidden", hidden);
}

float blockout_door_open(const BlockoutPiece &p) { return finite_bits(p.open_amount) ? std::min(1.0f, std::max(0.0f, p.open_amount)) : 0.0f; }

namespace {

constexpr float kHalfPi = 1.57079632679489661923f;

BlockoutLeafPlan make_leaf_plan(BlockoutLeafPlan::Kind kind, int index, const char *name, Vec3 origin, float sign, float travel) {
  BlockoutLeafPlan p;
  p.kind = kind, p.index = index, p.name = name, p.origin = origin, p.sign = sign, p.travel = travel;
  return p;
}

/* A slab in the leaf's own space (low and high corners), kept only when none of its sides is thinner than a part the kernel would also leave out. */
void add_slab(BlockoutLeafPlan &p, Vec3 lo, Vec3 hi) {
  if (hi.x - lo.x > kSmallest && hi.y - lo.y > kSmallest && hi.z - lo.z > kSmallest) p.boxes.push_back({lo, hi});
}

}  // namespace

void blockout_leaf_plans(const BlockoutPiece &bp, std::vector<BlockoutLeafPlan> &out) {
  out.clear();
  WindowShape s;
  if (!bp.is_styled_door() || !bp.leaf_on() || styled_too_large(bp) || !window_shape(bp, s)) return;
  using Plan = BlockoutLeafPlan;
  if (s.revolving) {  // (the wings: a post and four vanes in a cross, turning about the drum's axis; they stop just short of the drum's wall)
    const float r = 0.96f * s.drum, t = std::min(s.gt, r), h = s.head - s.sill;
    Plan p = make_leaf_plan(Plan::Wings, 0, "Wings", Vec3(0.0f, s.sill, 0.0f), 1.0f, 0.0f);
    add_slab(p, Vec3(-0.5f * t, 0.0f, -0.5f * t), Vec3(0.5f * t, h, 0.5f * t));
    add_slab(p, Vec3(0.5f * t, 0.0f, -0.5f * t), Vec3(r, h, 0.5f * t));
    add_slab(p, Vec3(-r, 0.0f, -0.5f * t), Vec3(-0.5f * t, h, 0.5f * t));
    add_slab(p, Vec3(-0.5f * t, 0.0f, 0.5f * t), Vec3(0.5f * t, h, r));
    add_slab(p, Vec3(-0.5f * t, 0.0f, -r), Vec3(0.5f * t, h, -0.5f * t));
    if (!p.boxes.empty()) out.push_back(std::move(p));
    return;
  }
  if (s.sliding) {  // (a slab on the wall's face, its back on the plane the reveal stops at, a frame's width wider than the opening each side and as much above it)
    const float cover = s.fw, width = s.w + 2.0f * cover, face = std::max(0.5f * s.fd, 0.5f * s.depth - kOpeningOvershoot);
    Plan p = make_leaf_plan(Plan::Slide, 0, "Leaf", Vec3(0.0f, s.sill, face), s.slide == 1 ? -1.0f : 1.0f, width);  // (Left is +X: see Hinge Side)
    add_slab(p, Vec3(-0.5f * width, 0.0f, 0.0f), Vec3(0.5f * width, s.head + cover - s.sill, s.gt));
    if (!p.boxes.empty()) out.push_back(std::move(p));
    return;
  }
  /* Hinged: the clear opening between the jambs, from the floor line to the frame's head (an Arched door's: to the line its round head springs from). Each leaf hangs on a jamb's inner
   * edge, at the frame's middle depth, and reaches toward the other jamb. */
  const float clear = s.w - 2.0f * s.fw;
  const float top = s.arched ? std::max(s.head - s.rise, s.sill) : s.head - s.fw;
  if (!(clear >= kBlockoutMinSize) || !(top - s.sill > kBlockoutMinSize)) return;
  auto hinged = [&](int index, const char *name, float sign, float length) {
    Plan p = make_leaf_plan(Plan::Swing, index, name, Vec3(sign * 0.5f * clear, s.sill, 0.0f), sign, 0.0f);
    const float far = -sign * length;
    add_slab(p, Vec3(std::min(0.0f, far), 0.0f, -0.5f * s.gt), Vec3(std::max(0.0f, far), top - s.sill, 0.5f * s.gt));
    if (!p.boxes.empty()) out.push_back(std::move(p));
  };
  if (s.doubled) {  // (the +X jamb is Left, as for a Single: Leaf L hangs there)
    hinged(0, "Leaf L", 1.0f, 0.5f * clear);
    hinged(1, "Leaf R", -1.0f, 0.5f * clear);
  }
  else hinged(0, "Leaf", s.hinge == 1 ? -1.0f : 1.0f, clear);
}

void blockout_part_plans(const BlockoutPiece &bp, std::vector<BlockoutLeafPlan> &out) {
  blockout_leaf_plans(bp, out);
  WindowShape s;
  /* A door over 100 m gets neither a hole nor parts (collect names it); a window of any size window_shape holds gets a hole, so it gets its parts too: hole and parts agree. */
  if (!bp.is_styled_opening() || (bp.is_styled_door() && styled_too_large(bp)) || !window_shape(bp, s) || s.revolving) return;
  /* Both parts stand at the middle of the hole's bottom line, in the wall's plane, and are made in that space; each keeps only the numbers its shape reads, so the Frame is not made again for
   * the Glass's thickness. */
  BlockoutPartShape base;
  base.w = s.w, base.h = s.h, base.fw = s.fw, base.bw = s.bw, base.nx = s.nx, base.ny = s.ny;
  base.door = s.door, base.arched = s.arched, base.round = s.round, base.rise = s.arched ? s.rise : 0.0f;
  auto fixed = [&](int part, const char *name) {
    BlockoutLeafPlan p;
    p.kind = BlockoutLeafPlan::Fixed, p.part = part, p.index = 0, p.name = name, p.origin = Vec3(0.0f, s.sill, 0.0f), p.shape = base;
    return p;
  };
  BlockoutLeafPlan frame = fixed(kPartKindFrame, "Frame");
  frame.shape.fd = s.fd, frame.shape.board = s.board, frame.shape.overhang = s.board ? s.overhang : 0.0f, frame.shape.board_t = s.board ? s.board_t : 0.0f;
  frame.shape.depth = s.board ? s.depth : 0.0f;
  out.push_back(std::move(frame));
  if (!s.door && s.glass) {
    BlockoutLeafPlan glass = fixed(kPartKindGlass, "Glass");
    glass.shape.gt = s.gt;
    out.push_back(std::move(glass));
  }
}

void blockout_leaf_pose(const BlockoutLeafPlan &plan, float open, Vec3 &position, float &yaw_degrees) {
  position = plan.origin, yaw_degrees = plan.yaw;  // (round 546: a copy's turn)
  if (plan.kind == BlockoutLeafPlan::Fixed) return;  // (a Frame or a Glass does not move with Open Amount)
  if (plan.kind == BlockoutLeafPlan::Slide) position += Quat::axis_angle(Vec3(0, 1, 0), plan.yaw * kDeg2Rad).rotate(Vec3(plan.sign * open * plan.travel, 0.0f, 0.0f));
  else yaw_degrees += plan.sign * open * 90.0f;
}

bool blockout_leaf_open_of(const BlockoutLeafPlan &plan, const Transform &local, float &open) {
  if (plan.kind == BlockoutLeafPlan::Slide || plan.kind == BlockoutLeafPlan::Fixed) return false;
  const Vec3 forward = local.rotation.rotate(Vec3(0.0f, 0.0f, 1.0f)), up = local.rotation.rotate(Vec3(0.0f, 1.0f, 0.0f));
  if (!(up.y > 0.9995f)) return false;  // (tipped over by hand: it is just an object turned)
  const float turned = std::remainder(std::atan2(forward.x, forward.z) - plan.yaw * kDeg2Rad, 2.0f * kPi);  // (round 546: relative to the copy's own turn)
  open = plan.sign * turned / kHalfPi;
  return finite_bits(open);
}

namespace {

/* A mesh being made of faces whose corners are given as points: a point that was given before is the same vertex (so the shells are closed and the lattice has no T-junctions), a corner given twice in a row
 * (an arch's point on a spring line the straight side ends at too) is dropped, and a face left with fewer than three corners is not made. */
struct PartMesh {
  Mesh &m;
  std::map<std::array<uint32_t, 3>, uint32_t> weld;
  std::vector<uint8_t> smooth;  // per face: 1 where the face is part of a curved side (shaded by angle)

  uint32_t vert(Vec3 p) {
    std::array<uint32_t, 3> key;
    std::memcpy(key.data(), &p, sizeof(key));
    const auto at = weld.find(key);
    if (at != weld.end()) return at->second;
    return weld[key] = m.add_vert(p);
  }
  void poly(const std::vector<Vec3> &pts, bool curved = false) {
    std::vector<uint32_t> v;
    for (const Vec3 &p : pts) {
      const uint32_t i = vert(p);
      if (v.empty() || v.back() != i) v.push_back(i);
    }
    while (v.size() > 1 && v.front() == v.back()) v.pop_back();
    if (v.size() < 3) return;
    m.add_face(v.data(), v.size());
    smooth.push_back(curved ? 1 : 0);
  }
  void face(std::initializer_list<Vec3> pts, bool curved = false) { poly(std::vector<Vec3>(pts), curved); }
  /* A closed box, faces out (the leaf's own order of corners: the Cube's). */
  void box(Vec3 lo, Vec3 hi) {
    weld.clear();  // (a box is a shell of its own: the sill board and the frame meet at edges, never at shared vertices - with an overhang of 0 their corners would merge and an edge would have four faces)
    const Vec3 a(lo.x, lo.y, hi.z), b(hi.x, lo.y, hi.z), c(hi.x, hi.y, hi.z), d(lo.x, hi.y, hi.z);  // front (+z), counter-clockwise from +z
    const Vec3 e(lo.x, lo.y, lo.z), f(hi.x, lo.y, lo.z), g(hi.x, hi.y, lo.z), h(lo.x, hi.y, lo.z);
    face({a, b, c, d}), face({f, e, h, g});
    face({e, f, b, a}), face({d, c, g, h});  // bottom (-y), top (+y)
    face({e, a, d, h}), face({b, f, g, c});  // left (-x), right (+x)
    weld.clear();
  }
  /* The solid between two outlines of one plane, `z0` to `z1` deep (z1 > z0): `outer` and `inner` are paths of the same length running counter-clockwise seen from +z, each point of one facing the
   * same point of the other; closed: the last joins the first, else the two ends are closed with a face. `curved[i]`: the sides between point i and i + 1 are of a curved path. */
  void ring(const std::vector<Vec3> &outer, const std::vector<Vec3> &inner, bool closed, float z0, float z1, const std::vector<uint8_t> &curved) {
    const size_t n = outer.size();
    auto at = [&](const std::vector<Vec3> &path, size_t i, float z) { return Vec3(path[i % n].x, path[i % n].y, z); };
    for (size_t i = 0; i + (closed ? 0 : 1) < n; i++) {
      const size_t j = i + 1;
      const bool arc = i < curved.size() && curved[i];
      face({at(outer, i, z1), at(outer, j, z1), at(inner, j, z1), at(inner, i, z1)});          // front
      face({at(inner, i, z0), at(inner, j, z0), at(outer, j, z0), at(outer, i, z0)});          // back
      face({at(outer, i, z0), at(outer, j, z0), at(outer, j, z1), at(outer, i, z1)}, arc);     // the outside
      face({at(inner, i, z1), at(inner, j, z1), at(inner, j, z0), at(inner, i, z0)}, arc);     // the inside (toward the light)
    }
    if (closed) return;
    face({at(outer, 0, z1), at(inner, 0, z1), at(inner, 0, z0), at(outer, 0, z0)});            // the start's cut
    face({at(inner, n - 1, z1), at(outer, n - 1, z1), at(outer, n - 1, z0), at(inner, n - 1, z0)});  // the end's cut
  }
  /* A convex outline extruded `z0` to `z1`: a slab. */
  void slab(const std::vector<Vec3> &path, float z0, float z1, const std::vector<uint8_t> &curved) {
    const size_t n = path.size();
    std::vector<Vec3> front, back;
    for (size_t i = 0; i < n; i++) front.push_back(Vec3(path[i].x, path[i].y, z1)), back.push_back(Vec3(path[n - 1 - i].x, path[n - 1 - i].y, z0));
    poly(front), poly(back);
    for (size_t i = 0; i < n; i++) {
      const size_t j = (i + 1) % n;
      face({Vec3(path[i].x, path[i].y, z0), Vec3(path[j].x, path[j].y, z0), Vec3(path[j].x, path[j].y, z1), Vec3(path[i].x, path[i].y, z1)}, i < curved.size() && curved[i]);
    }
  }
};

/* The breaks along one axis of a window's frame: `lo` .. `hi` with a frame `fl` thick at the low end and `fh` at the high end (0: none, the light runs to the edge) and `n` lights with a bar of `bar`
 * between them. `light[k]` says whether the interval k between break k and k + 1 is a light. */
void part_axis(float lo, float hi, int n, float fl, float fh, float bar, std::vector<float> &br, std::vector<uint8_t> &light) {
  br.assign(1, lo), light.clear();
  const float c = (hi - lo - fl - fh - (float)(n - 1) * bar) / (float)n;
  if (fl > 0.0f) br.push_back(lo + fl), light.push_back(0);
  for (int i = 0; i < n; i++) {
    br.push_back(br.back() + c), light.push_back(1);
    if (i + 1 < n) br.push_back(br.back() + bar), light.push_back(0);
  }
  br.back() = hi - fh;
  if (fh > 0.0f) br.push_back(hi), light.push_back(0);
}

/* The outlines of a round or arched hole in the part's space (y up from the bottom of the hole): `inset` pulls the shape in by the frame's width, round and at the sides; a door's has no bottom rail (the
 * path is open and runs along the floor line). The path runs counter-clockwise from +z. `curved[i]`: the segment from point i to i + 1 is on the curve. */
void part_outline(const BlockoutPartShape &s, float inset, std::vector<Vec3> &path, std::vector<uint8_t> &curved) {
  path.clear(), curved.clear();
  const float a = 0.5f * s.w - inset;
  if (s.round) {
    const int n = 32;
    const float b = 0.5f * s.h - inset, cy = 0.5f * s.h;
    for (int i = 0; i < n; i++) {
      const float t = 6.28318530717958647692f * (float)i / (float)n;
      path.push_back(Vec3(a * std::cos(t), cy + b * std::sin(t), 0.0f)), curved.push_back(1);
    }
    return;
  }
  const float lo = s.door ? 0.0f : inset, spring = std::max(s.h - s.rise, lo), b = std::max(1e-4f, (s.h - inset) - spring);
  const int n = 16;
  if (!s.door) path.push_back(Vec3(-a, lo, 0.0f)), curved.push_back(0);  // (a window's bottom edge, left to right; a door's path starts on the right jamb's foot)
  path.push_back(Vec3(a, lo, 0.0f)), curved.push_back(0);
  for (int i = 0; i <= n; i++) {
    const float t = 3.14159265358979323846f * (float)i / (float)n;
    path.push_back(Vec3(a * std::cos(t), spring + b * std::sin(t), 0.0f)), curved.push_back(i < n ? 1 : 0);
  }
  if (s.door) path.push_back(Vec3(-a, lo, 0.0f)), curved.push_back(0);
  else curved.back() = 0;
}

void frame_mesh(PartMesh &pm, const BlockoutPartShape &s) {
  const float hz = 0.5f * s.fd;
  if (s.round || s.arched) {
    std::vector<Vec3> outer, inner;
    std::vector<uint8_t> curved, curved_in;
    part_outline(s, 0.0f, outer, curved);
    part_outline(s, s.fw, inner, curved_in);
    pm.ring(outer, inner, !s.door, -hz, hz, curved);
  }
  else {
    std::vector<float> xs, ys;
    std::vector<uint8_t> lx, ly;
    part_axis(-0.5f * s.w, 0.5f * s.w, s.nx, s.fw, s.fw, s.bw, xs, lx);
    part_axis(0.0f, s.h, s.ny, s.door ? 0.0f : s.fw, s.fw, s.bw, ys, ly);
    auto solid = [&](int i, int j) { return i >= 0 && j >= 0 && i < (int)lx.size() && j < (int)ly.size() && !(lx[(size_t)i] && ly[(size_t)j]); };
    for (int j = 0; j < (int)ly.size(); j++)
      for (int i = 0; i < (int)lx.size(); i++) {
        if (!solid(i, j)) continue;
        const float x0 = xs[(size_t)i], x1 = xs[(size_t)i + 1], y0 = ys[(size_t)j], y1 = ys[(size_t)j + 1];
        pm.face({Vec3(x0, y0, hz), Vec3(x1, y0, hz), Vec3(x1, y1, hz), Vec3(x0, y1, hz)});
        pm.face({Vec3(x0, y1, -hz), Vec3(x1, y1, -hz), Vec3(x1, y0, -hz), Vec3(x0, y0, -hz)});
        if (!solid(i, j - 1)) pm.face({Vec3(x0, y0, -hz), Vec3(x1, y0, -hz), Vec3(x1, y0, hz), Vec3(x0, y0, hz)});
        if (!solid(i, j + 1)) pm.face({Vec3(x1, y1, -hz), Vec3(x0, y1, -hz), Vec3(x0, y1, hz), Vec3(x1, y1, hz)});
        if (!solid(i - 1, j)) pm.face({Vec3(x0, y1, -hz), Vec3(x0, y0, -hz), Vec3(x0, y0, hz), Vec3(x0, y1, hz)});
        if (!solid(i + 1, j)) pm.face({Vec3(x1, y0, -hz), Vec3(x1, y1, -hz), Vec3(x1, y1, hz), Vec3(x1, y0, hz)});
      }
  }
  if (s.board) {  // (the board under a window: wider than it, and out past the wall's two faces)
    const float x = 0.5f * s.w + s.overhang, z = std::max(hz, 0.5f * s.depth - kOpeningOvershoot) + s.overhang;
    pm.box(Vec3(-x, -s.board_t, -z), Vec3(x, 0.0f, z));
  }
}

void glass_mesh(PartMesh &pm, const BlockoutPartShape &s) {
  const float hz = 0.5f * s.gt;
  if (s.round || s.arched) {
    std::vector<Vec3> path;
    std::vector<uint8_t> curved;
    part_outline(s, s.fw, path, curved);
    pm.slab(path, -hz, hz, curved);
    return;
  }
  std::vector<float> xs, ys;
  std::vector<uint8_t> lx, ly;
  part_axis(-0.5f * s.w, 0.5f * s.w, s.nx, s.fw, s.fw, s.bw, xs, lx);
  part_axis(0.0f, s.h, s.ny, s.fw, s.fw, s.bw, ys, ly);
  for (size_t j = 0; j < ly.size(); j++)
    for (size_t i = 0; i < lx.size(); i++)
      if (lx[i] && ly[j]) pm.box(Vec3(xs[i], ys[j], -hz), Vec3(xs[i + 1], ys[j + 1], hz));
}

}  // namespace

MeshPtr blockout_leaf_mesh(const BlockoutLeafPlan &plan, float texture_scale) {
  auto mesh = std::make_shared<Mesh>();
  mesh->name = plan.name;
  if (plan.kind == BlockoutLeafPlan::Fixed) {
    PartMesh pm{*mesh, {}, {}};
    if (plan.part == kPartKindGlass) glass_mesh(pm, plan.shape);
    else frame_mesh(pm, plan.shape);
    if (std::any_of(pm.smooth.begin(), pm.smooth.end(), [](uint8_t v) { return v != 0; })) {  // (a curved side shades by angle, as the Blockout's own curved faces do)
      mesh->smooth = true, mesh->smooth_angle = 40.0f;
      mesh->face_smooth = pm.smooth;
    }
  }
  static const uint32_t kFaces[6][4] = {{0, 1, 3, 2}, {4, 6, 7, 5}, {0, 4, 5, 1}, {2, 3, 7, 6}, {0, 2, 6, 4}, {1, 5, 7, 3}};
  for (const auto &box : plan.boxes) {
    const Vec3 lo = box.first, hi = box.second, centre = (lo + hi) * 0.5f;
    const uint32_t first = (uint32_t)mesh->positions.size();
    for (int i = 0; i < 8; i++) mesh->add_vert(Vec3(i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z));
    for (const auto &f : kFaces) {
      uint32_t v[4] = {first + f[0], first + f[1], first + f[2], first + f[3]};
      const Vec3 a = mesh->positions[v[0]], b = mesh->positions[v[1]], c = mesh->positions[v[2]];
      if (dot(cross(b - a, c - a), (a + c) * 0.5f - centre) < 0.0f) std::swap(v[1], v[3]);  // (faces outward, as the Cube's)
      mesh->add_face({v[0], v[1], v[2], v[3]});
    }
  }
  mesh->uvs.assign(mesh->corner_verts.size(), Vec2(0.0f, 0.0f));
  const double scale = texture_scale > 0.0f && finite_bits(texture_scale) ? (double)texture_scale : 1.0;
  for (size_t f = 0; f < mesh->face_count(); f++) project_face(*mesh, f, scale, nullptr);
  mesh->face_material.assign(mesh->face_count(), 0);
  mesh->touch();
  return mesh;
}

uint64_t blockout_leaf_key(const BlockoutLeafPlan &plan, float texture_scale, const std::string &material) {
  uint64_t h = hash_mix(kFnvBasis, (uint64_t)plan.kind | (uint64_t)(uint32_t)plan.index << 8 | (uint64_t)plan.boxes.size() << 40);
  h = fnv1a(plan.name, std::strlen(plan.name), h);
  for (int a = 0; a < 3; a++) h = mix_float(h, plan.origin[a]);
  h = mix_float(mix_float(h, plan.sign), plan.travel);
  if (plan.yaw != 0.0f) h = mix_float(h, plan.yaw);  // (round 546: a copy turned another way is placed again - only when turned, so the keys round 515 saved stay valid)
  for (const auto &box : plan.boxes)
    for (int a = 0; a < 3; a++) h = mix_float(mix_float(h, box.first[a]), box.second[a]);
  if (plan.kind == BlockoutLeafPlan::Fixed) {  // (a leaf's key is what round 515 wrote: the scenes it saved keep their leaves)
    const BlockoutPartShape &s = plan.shape;
    for (float v : {s.w, s.h, s.fw, s.bw, s.fd, s.gt, s.rise, s.overhang, s.board_t, s.depth}) h = mix_float(h, v);
    h = hash_mix(h, (uint64_t)(uint32_t)s.nx | (uint64_t)(uint32_t)s.ny << 16 | (uint64_t)s.door << 32 | (uint64_t)s.arched << 33 | (uint64_t)s.round << 34 | (uint64_t)s.board << 35 | (uint64_t)plan.part << 40);
  }
  h = mix_float(h, texture_scale);
  return fnv1a(material.data(), material.size(), h);
}

uint64_t blockout_mesh_hash(const Mesh &m) {
  uint64_t h = hash_mix(kFnvBasis, m.positions.size());
  h = mix_bytes(h, m.positions.data(), m.positions.size() * sizeof(Vec3));
  h = hash_mix(h, m.face_count());
  h = mix_bytes(h, m.face_offsets.data(), m.face_offsets.size() * sizeof(uint32_t));
  h = mix_bytes(h, m.corner_verts.data(), m.corner_verts.size() * sizeof(uint32_t));
  h = mix_bytes(h, m.uvs.data(), m.uvs.size() * sizeof(Vec2));
  h = mix_bytes(h, m.face_material.data(), m.face_material.size() * sizeof(int32_t));
  h = mix_bytes(h, m.face_smooth.data(), m.face_smooth.size());
  h = mix_bytes(h, m.sharp_edges.data(), m.sharp_edges.size() * sizeof(uint64_t));
  h = mix_bytes(h, m.seams.data(), m.seams.size() * sizeof(uint64_t));
  h = mix_bytes(h, m.loose_edges.data(), m.loose_edges.size() * sizeof(uint64_t));
  h = mix_bytes(h, m.custom_normals.data(), m.custom_normals.size() * sizeof(Vec3));
  /* An all-zero polygroup list or sculpt mask is no list and no mask (the scene file drops them): equal to none for the hash. */
  const bool any_group = std::any_of(m.face_group.begin(), m.face_group.end(), [](int32_t v) { return v != 0; });
  const bool any_mask = std::any_of(m.sculpt_mask.begin(), m.sculpt_mask.end(), [](float v) { return v != 0.0f; });
  if (any_group) h = mix_bytes(h, m.face_group.data(), m.face_group.size() * sizeof(int32_t));
  if (any_mask) h = mix_bytes(h, m.sculpt_mask.data(), m.sculpt_mask.size() * sizeof(float));
  h = mix_float(h, m.smooth_angle);
  for (const VertexGroup &g : m.vertex_groups) h = mix_bytes(hash_mix(h, fnv1a(g.name.data(), g.name.size())), g.weights.data(), g.weights.size() * sizeof(float));
  for (const ShapeKey &k : m.shape_keys) h = mix_bytes(hash_mix(h, fnv1a(k.name.data(), k.name.size())), k.delta.data(), k.delta.size() * sizeof(Vec3));
  return hash_mix(h, (uint64_t)m.smooth | (uint64_t)m.seams_sharp << 1 | (uint64_t)m.vertex_groups.size() << 8 | (uint64_t)m.shape_keys.size() << 24);
}

GameObject *blockout_pieces_holder(const GameObject &baked) {
  const BlockoutBaked *bk = baked.get<BlockoutBaked>();
  const uint64_t id = bk ? std::strtoull(bk->pieces_id.c_str(), nullptr, 10) : 0;
  GameObject *by_name = nullptr;
  for (GameObject *c : baked.children) {
    if (id && c->id == id) return c;  // (a child, so a number that means another object in a reloaded scene is not taken)
    if (!by_name && c->name == kBlockoutPiecesName && !c->get<Blockout>()) by_name = c;
  }
  return by_name;
}

void blockout_baked_sources(const GameObject &baked, std::vector<uint64_t> &out) {
  const GameObject *holder = blockout_pieces_holder(baked);
  if (!holder) return;
  std::function<void(const GameObject &)> walk = [&](const GameObject &g) {
    for (const GameObject *c : g.children) {
      if (!c->active || c->get<Blockout>()) continue;
      const BlockoutPiece *bp = c->get<BlockoutPiece>();
      if (bp && bp->enabled && bp->shape == (int)blockout::Shape::Mesh && bp->opening == 0)
        if (const GameObject *src = resolve_mesh_piece(*bp, nullptr)) out.push_back(src->id);
      walk(*c);
    }
  };
  walk(*holder);
}

const BlockoutHandle *blockout_handle_named(const std::vector<BlockoutHandle> &handles, const std::string &name) {
  std::string n;
  for (char c : name) n += (char)std::tolower((unsigned char)c);
  if (n.size() == 2 && (n[1] == '+' || n[1] == '-')) std::swap(n[0], n[1]);  // ("x+" is "+x")
  if (n == "radius") n = "side";
  for (const BlockoutHandle &h : handles)
    if (h.name == n || (n == "side" && h.name == "radius")) return &h;
  if (n == "width")
    for (const BlockoutHandle &h : handles)
      if (h.kind == BlockoutHandle::OpenWidth && h.name == "+x") return &h;
  return nullptr;
}

/* ===================================================================== */
/* Scale (round 496, task 0480, ADR 0135)                                 */
/* ===================================================================== */

namespace {
/* Two round axes in one radius: the one that changed more, so a cylinder scaled along X (or Z) stays round and a scale of both takes the larger. */
float round_pick(float a, float b) {
  const float la = std::fabs(std::log(std::max(a, 1e-12f))), lb = std::fabs(std::log(std::max(b, 1e-12f)));
  return la >= lb ? a : b;
}
}  // namespace

bool blockout_piece_scale(BlockoutPiece &p, Vec3 f) {
  if (p.shape == (int)blockout::Shape::Mesh && p.opening == 0) return false;
  for (int a = 0; a < 3; a++) f[a] = finite_bits(f[a]) ? std::fabs(f[a]) : 1.0f;
  /* A number grown, stopped at the smallest size; a factor of exactly 1 leaves it as it is (a scale by nothing changes no bit). */
  auto grow = [](float &v, float k) {
    if (k == 1.0f || !finite_bits(v)) return;
    v = std::min(kBlockoutMaxSize, std::max(kBlockoutMinSize, std::fabs(v) * k));
  };
  auto place = [](float &v, float k) {  // (an outline's corner: any sign, kept in range)
    if (finite_bits(v)) v = std::max(-kBlockoutMaxSize, std::min(kBlockoutMaxSize, v * k));
  };
  auto round_k = [](float a, float b) { return round_pick(a, b); };
  if (p.opening != 0) {  // (a door or window: width across, sill to head up, depth through the wall)
    grow(p.width, f.x);
    if (f.y != 1.0f && finite_bits(p.sill)) p.sill = std::min(kBlockoutMaxSize - kBlockoutMinSize, std::max(0.0f, p.sill * f.y));
    if (f.y != 1.0f && finite_bits(p.head))
      p.head = std::min(kBlockoutMaxSize, std::max(finite_bits(p.sill) ? p.sill + kBlockoutMinSize : kBlockoutMinSize, p.head * f.y));
    /* Depth is the wall's thickness + 0.2 (0.1 m through each face, blockout_stand_opening): the scale grows the wall part and keeps the overshoot. */
    if (f.z != 1.0f && finite_bits(p.depth) && std::fabs(p.depth) > 2.0f * kOpeningOvershoot)
      p.depth = std::min(kBlockoutMaxSize, std::max(kBlockoutMinSize, (std::fabs(p.depth) - 2.0f * kOpeningOvershoot) * f.z + 2.0f * kOpeningOvershoot));
    else grow(p.depth, f.z);
    /* Round 498: a window's style numbers grow with it - the frame's width in the window's plane, its depth and the board's reach through the wall, the head's rise
     * with the height. (Pane counts stay: a bigger window has bigger panes.) A zero rise is a half circle and follows the width by itself. */
    if (p.opening == 2) {
      grow(p.frame_width, round_k(f.x, f.y));
      grow(p.frame_depth, f.z);
      if (p.sill_overhang > 0.0f) grow(p.sill_overhang, round_k(f.x, f.z));  // (0 stays 0)
      if (p.arch_rise > 0.0f) grow(p.arch_rise, f.y);
    }
    /* Round 499: a door's frame and head as a window's; the leaf's thickness through the wall (as the frame's depth); the drum's radius with the width (a round
     * piece: the width's factor, so a drum scaled with its door stays round). Open Amount and the sides are not sizes. */
    if (p.opening == 1) {
      grow(p.frame_width, round_k(f.x, f.y));
      grow(p.frame_depth, f.z);
      grow(p.leaf_thickness, f.z);
      grow(p.drum_radius, f.x);
      if (p.arch_rise > 0.0f) grow(p.arch_rise, f.y);
    }
    return true;
  }
  if (p.is_preset()) {
    /* Round 500: sizes grow along their own axes - Post Spacing too (it is a size: a railing scaled by 2 has the same posts twice as far apart) - and a size of 0 (no plinth, a solid
     * roof, no overhang, no post) stays 0. Counts, angles and Taper stay. A roof's Pitch follows the ratio of its rise to its run (f.y over f.z); an Arcade's half circle (Arch Rise 0)
     * is made explicit when the scale is uneven, so that it grows with f.y and not f.x. */
    const float xz = round_k(f.x, f.z);
    auto grow = [&](float &v, float k) {
      if (v == 0.0f) return;
      if (k == 1.0f || !finite_bits(v)) return;
      v = std::min(kBlockoutMaxSize, std::max(kBlockoutMinSize, std::fabs(v) * k));
    };
    switch (p.preset) {
      case kPresetColumn:
      case kPresetPilaster:
        grow(p.radius, xz), grow(p.height, f.y), grow(p.base_height, f.y), grow(p.capital_height, f.y), grow(p.base_width, xz), grow(p.capital_width, xz);
        break;
      case kPresetBeam:
        for (int a = 0; a < 3; a++) grow(p.size[a], f[a]);
        break;
      case kPresetRailing:
        grow(p.length, f.x), grow(p.rail_height, f.y), grow(p.post_size, xz), grow(p.rail_size, xz), grow(p.post_spacing, f.x);
        for (Vec2 &q : p.outline) place(q.x, f.x), place(q.y, f.z);
        break;
      case kPresetRoof:
        grow(p.length, f.x), grow(p.span, f.z), grow(p.overhang, xz), grow(p.thickness, f.y);
        for (Vec2 &q : p.outline) place(q.x, f.x), place(q.y, f.z);
        if (f.y != f.z && finite_bits(p.pitch))
          p.pitch = std::min(85.0f, std::max(0.0f, std::atan(std::tan(std::min(85.0f, std::max(0.0f, p.pitch)) * 3.14159265f / 180.0f) * f.y / std::max(1e-6f, f.z)) * 180.0f / 3.14159265f));
        break;
      case kPresetPortico:
      case kPresetPergola:
        grow(p.length, f.x), grow(p.depth, f.z), grow(p.height, f.y), grow(p.post_size, xz), grow(p.thickness, f.y);
        break;
      case kPresetStairsL:
        if (p.second_run == 0 && f.x != f.z) p.second_run = p.length;
        if (p.second_run != 0) grow(p.second_run, f.x);
        if (p.landing_extra != 0) grow(p.landing_extra, f.x);
        [[fallthrough]];
      case kPresetStairsU:
        if (p.preset == kPresetStairsU) {
          if (p.second_run != 0) grow(p.second_run, f.z);
          p.landing_extra = std::clamp((p.stair_width+p.landing_extra)*f.z - p.stair_width*f.x, 0.0f, 200.0f);
        }
        grow(p.stair_width, p.preset == kPresetStairsU ? f.x : xz), grow(p.total_height, f.y), grow(p.length, f.z);
        break;
      case kPresetSpiral: grow(p.radius, xz), grow(p.inner_radius, xz), grow(p.total_height, f.y); break;
      case kPresetArcade:
        if (p.arch_rise == 0.0f && f.y != f.x && finite_bits(p.span)) p.arch_rise = std::min(kBlockoutMaxSize, std::max(kBlockoutMinSize, 0.5f * std::fabs(p.span) * f.y));
        else if (p.arch_rise > 0.0f) grow(p.arch_rise, f.y);
        grow(p.span, f.x), grow(p.column_width, f.x), grow(p.arch_thickness, f.x), grow(p.height, f.y), grow(p.depth, f.z);
        break;
      default: break;
    }
    return true;
  }
  switch ((blockout::Shape)p.shape) {
    case blockout::Shape::Convex:
      return false;
    case blockout::Shape::Box:
    case blockout::Shape::Wedge:
    case blockout::Shape::Stairs:
      for (int a = 0; a < 3; a++) grow(p.size[a], f[a]);
      break;
    case blockout::Shape::Cylinder:
      grow(p.radius, round_k(f.x, f.z));
      grow(p.height, f.y);
      break;
    case blockout::Shape::Sphere:
      grow(p.radius, round_k(round_k(f.x, f.y), f.z));
      if (p.sphere_height > 0) grow(p.sphere_height, round_k(round_k(f.x, f.y), f.z));
      break;
    case blockout::Shape::Arch: {
      const float k = round_k(f.x, f.y);  // (the ring lies in the piece's XY plane)
      grow(p.radius, k);
      /* The inner radius may be 0 (a filled arch, the Subtract tool's): it scales with a floor of 0 and stays below the radius, as F9 keeps it. */
      if (k != 1.0f && finite_bits(p.inner_radius) && finite_bits(p.radius))
        p.inner_radius = std::max(0.0f, std::min(std::fabs(p.inner_radius) * k, p.radius - kBlockoutMinSize));
      grow(p.height, f.z);  // (an arch's depth)
      break;
    }
    case blockout::Shape::Outline:
      for (Vec2 &q : p.outline) {
        place(q.x, f.x);
        place(q.y, f.z);  // (the outline's second number is z)
      }
      grow(p.height, f.y);
      break;
    case blockout::Shape::Mesh:
      return false;
  }
  if (finite_bits(p.blend) && p.blend > 0.0f) p.blend = std::min(100.0f, p.blend * std::min(f.x, std::min(f.y, f.z)));
  return true;
}

namespace {

bool is_numbers_piece(const GameObject &g) {
  const BlockoutPiece *bp = g.get<BlockoutPiece>();
  return bp && (bp->shape != (int)blockout::Shape::Mesh || bp->opening != 0);
}

bool has_piece_below(const GameObject &g) {
  for (const GameObject *c : g.children)
    if (c->get<BlockoutPiece>() || has_piece_below(*c)) return true;
  return false;
}

/* An object with geometry of its own (a mesh piece, a plain mesh object, a baked Blockout) that holds pieces: its scale is the geometry's, so it grows
 * as a Leaf's does and is no Carrier (the pieces below follow through their world axes). A Blockout is no such object though it has a mesh. */
bool has_own_geometry(const GameObject &g) {
  if (g.get<Blockout>()) return false;
  if (g.get<BlockoutPiece>()) return !is_numbers_piece(g);
  return g.get<MeshFilter>() || g.get<BlockoutBaked>();
}

bool is_carrier(const GameObject &g) { return g.get<Blockout>() || (has_piece_below(g) && !has_own_geometry(g)); }

/* A scale that goes through the numbers: a Blockout (or anything inside one) that is a piece with numbers, is a Blockout, or has pieces below it. */
bool takes_scale_in_numbers(const GameObject &g) {
  if (g.get<Blockout>()) return true;
  if (!blockout_of_piece(g)) return false;
  return is_numbers_piece(g) || has_piece_below(g);
}

void collect_scale(const GameObject &g, BlockoutScaleSet &out, Vec3 outer) {
  if (out.has(g.id)) return;
  if (g.get<BlockoutLeaf>()) return;  // (round 515: a door's leaf object takes its size and place from the door's numbers, which the scale changes: the editor makes it again)
  if (g.get<Blockout>()) {  // (the scale a fold takes out of this Blockout's own transform: what a room's wall in its space grows by)
    const Vec3 s = g.local().scale;
    for (int a = 0; a < 3; a++) outer[a] *= finite_bits(s[a]) && s[a] != 0.0f ? std::fabs(s[a]) : 1.0f;  // (a Blockout inside a Blockout: the product, both are folded out of the walls below)
  }
  BlockoutScaleSet::Entry e;
  e.id = g.id, e.local0 = g.local(), e.world0 = g.world_matrix(), e.outer = outer;
  if (is_numbers_piece(g)) {
    e.role = BlockoutScaleSet::Numbers;
    e.before = *g.get<BlockoutPiece>();
  }
  else e.role = is_carrier(g) ? BlockoutScaleSet::Carrier : BlockoutScaleSet::Leaf;
  out.entries.push_back(std::move(e));
  out.ids.insert(g.id);
  for (const GameObject *c : g.children) collect_scale(*c, out, outer);
}

float sign_of(float v) { return v < 0.0f ? -1.0f : v > 0.0f ? 1.0f : 0.0f; }  // (a zero axis stays zero: the object stays flat there)

int depth_of(const GameObject &g) {
  int n = 0;
  for (const GameObject *a = g.parent; a; a = a->parent) n++;
  return n;
}

/* How much longer the world matrix `d` makes the vector `m` than `now` (the object's own axis as it stands) is; 1 for what cannot be told. */
float axis_growth(const Mat4 &d, const Vec3 &m, const Vec3 &now) {
  const float have = length(now), want = length(d.dir(m));
  if (!(have > 1e-12f) || !(length(m) > 1e-12f) || !finite_bits(want) || !finite_bits(have)) return 1.0f;  // (a flat piece stays flat: nothing to grow)
  const float r = want / have;
  return std::fabs(r - 1.0f) < 1e-6f ? 1.0f : r;
}

/* What a round piece's fold leaves on its own Scale so the world shape stays: the round axes were made one radius (the farther factor), the rest of each axis's
 * factor is the piece's Scale (it never shears: the piece's own axes). 1 1 1 for every other shape and for an even scale. */
Vec3 round_residual(const BlockoutPiece &p, const Vec3 &f) {
  Vec3 r(1.0f, 1.0f, 1.0f);
  auto share = [&](int a, int b, float k) {
    for (int i : {a, b})
      if (k > 0.0f && f[i] > 0.0f && std::fabs(f[i] / k - 1.0f) > 1e-5f) r[i] = f[i] / k;
  };
  if (p.opening != 0) return r;
  if (p.is_preset()) {  // (round 500: the round things of a preset - a column's shaft, a spiral - stay round)
    if (p.preset == kPresetColumn || p.preset == kPresetPilaster || p.preset == kPresetSpiral) share(0, 2, round_pick(f.x, f.z));
    return r;
  }
  switch ((blockout::Shape)p.shape) {
    case blockout::Shape::Cylinder: share(0, 2, round_pick(f.x, f.z)); break;
    case blockout::Shape::Arch: share(0, 1, round_pick(f.x, f.y)); break;
    case blockout::Shape::Sphere: {
      const float k = round_pick(round_pick(f.x, f.y), f.z);
      share(0, 1, k);
      share(2, 2, k);
      break;
    }
    default: break;
  }
  return r;
}

}  // namespace

void blockout_scale_collect(const std::vector<GameObject *> &roots, BlockoutScaleSet &out) {
  out = BlockoutScaleSet();
  std::vector<const GameObject *> order;  // (shallowest first, so a child selected before its parent still has its parent before it in the set)
  for (const GameObject *g : roots)
    if (g && takes_scale_in_numbers(*g)) order.push_back(g);
  std::stable_sort(order.begin(), order.end(), [](const GameObject *a, const GameObject *b) { return depth_of(*a) < depth_of(*b); });
  for (const GameObject *g : order) collect_scale(*g, out, Vec3(1.0f, 1.0f, 1.0f));
}

void blockout_scale_restore(Scene &scene, const BlockoutScaleSet &set) {
  for (const BlockoutScaleSet::Entry &e : set.entries) {
    GameObject *g = scene.find(e.id);
    if (!g) continue;
    g->set_local(e.local0);
    if (e.role != BlockoutScaleSet::Numbers) continue;
    if (BlockoutPiece *bp = g->get<BlockoutPiece>()) *bp = e.before;
  }
}

void blockout_scale_apply(Scene &scene, const BlockoutScaleSet &set, const Mat4 &d, bool fold) {
  for (const BlockoutScaleSet::Entry &e : set.entries) {  // (parents first: a child reads its parent as it is now)
    GameObject *g = scene.find(e.id);
    if (!g) continue;
    Vec3 at = d.point(e.world0.translation());
    if (!finite_bits(at.x) || !finite_bits(at.y) || !finite_bits(at.z)) at = e.world0.translation();  // (a typed 1e39 is inf: the object stays where it is)
    Transform t = e.local0;
    if (e.role == BlockoutScaleSet::Carrier && !fold) {
      g->set_local(t);
      g->set_world_position(at);
      continue;
    }
    /* The object's own scale set aside (a mirror stays): what is left of its axes is its parents' and its turn. */
    for (int a = 0; a < 3; a++) t.scale[a] = sign_of(e.local0.scale[a]);
    g->set_local(t);
    if (e.role == BlockoutScaleSet::Carrier) {
      g->set_world_position(at);
      if (fold)
        if (Blockout *b = g->get<Blockout>()) {  // (a texture tile keeps its size in the world; the Field Cell is left as it is: it only sets how fine the build is)
          const float u = std::cbrt(e.outer.x * e.outer.y * e.outer.z);
          if (finite_bits(u) && u > 0)
            for (float &v : b->class_scale)
              if (v > 0) v = std::min(1000.0f, std::max(0.001f, v * u));
          if (finite_bits(u) && finite_bits(b->texture_scale) && std::fabs(u - 1.0f) > 1e-6f) b->texture_scale = std::min(1000.0f, std::max(0.001f, b->texture_scale * u));
        }
      continue;
    }
    const Mat4 &now = g->world_matrix();
    Vec3 f;
    for (int a = 0; a < 3; a++) f[a] = axis_growth(d, e.world0.column(a), now.column(a));
    if (e.role == BlockoutScaleSet::Numbers) {
      if (BlockoutPiece *bp = g->get<BlockoutPiece>()) {
        *bp = e.before;
        const bool changed = blockout_piece_scale(*bp, f);
        /* A fillet is metres in the Blockout's space, like a wall: the piece's own old scale is no growth of it; only the user's scale along the piece's world axes
         * and, in a fold, the Blockout's own folded scale count. */
        if (changed && bp->opening == 0 && finite_bits(e.before.blend) && e.before.blend > 0.0f) {
          float k = std::min(e.outer.x, std::min(e.outer.y, e.outer.z));
          if (!fold) {
            k = 1e30f;
            for (int a = 0; a < 3; a++) k = std::min(k, axis_growth(d, e.world0.column(a), e.world0.column(a)));
          }
          bp->blend = std::min(100.0f, e.before.blend * (finite_bits(k) && k > 0.0f ? k : 1.0f));
        }
        if (fold) {  // (a round piece with an uneven fold keeps the rest of the ratio on its own Scale: the world shape stays)
          // Mirror the parent Blockout's texture scale fold without turning inheritance into an override.
          const float u = std::cbrt(e.outer.x*e.outer.y*e.outer.z);
          if (finite_bits(u) && u > 0 && std::fabs(u-1.0f) > 1e-6f) {
            auto tile = [u](float &v) { if (v > 0) v = safe_scale(v*u); };
            tile(bp->texture_scale);
            for (auto &scale : bp->class_scale) tile(scale);
            for (auto &face : bp->face_surfaces) {
              tile(face.scale);
              if (face.blend > 0) face.blend = std::min(100.0f, face.blend*u);
            }
            if (bp->material_blend > 0) bp->material_blend = std::min(100.0f, bp->material_blend*u);
          }
          const Vec3 rr = round_residual(*bp, f);
          for (int a = 0; a < 3; a++) t.scale[a] = sign_of(e.local0.scale[a]) * rr[a];
          if (t.scale.x != sign_of(e.local0.scale.x) || t.scale.y != sign_of(e.local0.scale.y) || t.scale.z != sign_of(e.local0.scale.z)) g->set_local(t);
        }
        if (fold && bp->room) {  // (a wall is in the Blockout's space: only the Blockout's own scale, folded out, would have stretched it)
          const float wall_k = std::sqrt(e.outer.x * e.outer.z);
          auto thick = [](float &v, float k) {
            if (k != 1.0f && finite_bits(v)) v = std::min(1000.0f, std::max(0.0f, v * k));
          };
          thick(bp->wall, wall_k), thick(bp->floor, e.outer.y), thick(bp->ceiling, e.outer.y);
        }
      }
    }
    else {
      for (int a = 0; a < 3; a++) t.scale[a] *= f[a];
      g->set_local(t);
    }
    g->set_world_position(at);
  }
}

bool blockout_scale_uneven(const Vec3 &s) {
  float lo = 1e30f, hi = 0.0f;
  for (int a = 0; a < 3; a++) {
    const float v = std::fabs(s[a]);
    lo = std::min(lo, v), hi = std::max(hi, v);
  }
  return finite_bits(hi) && hi > lo * 1.0001f;
}

void blockout_uneven_scales(const GameObject &blockout, std::vector<BlockoutUnevenScale> &out) {
  for (const GameObject *a = &blockout; a; a = a->parent)
    if (blockout_scale_uneven(a->local().scale)) out.push_back({a->id, a != &blockout});
  std::function<void(const GameObject &)> walk = [&](const GameObject &g) {
    for (const GameObject *c : g.children) {
      if (c->get<Blockout>()) continue;
      if (has_piece_below(*c) && !has_own_geometry(*c) && blockout_scale_uneven(c->local().scale)) out.push_back({c->id, false});
      walk(*c);
    }
  };
  walk(blockout);
}

}  // namespace bl
