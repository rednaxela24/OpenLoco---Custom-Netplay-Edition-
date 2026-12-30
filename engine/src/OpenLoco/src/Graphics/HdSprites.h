#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
#include <string_view>

// v5.0 sharp world ("HD"): the main view can be drawn at twice the resolution of the
// interface. Every sprite then needs a version with twice the pixels - taken from an HD
// pack (pictures made outside the game, e.g. by an AI upscaler, kept in the game palette so
// night, lights and company colours keep working) or, where none exists, the original
// sprite with each pixel doubled.
namespace OpenLoco::Gfx
{
    struct G1Element;
}

namespace OpenLoco::Gfx::Hd
{
    // Which object an image number belongs to: object images are numbered in load order,
    // so packs are keyed by object name and the image's index inside that object.
    enum class ImagesOf : uint8_t
    {
        things,
        ground, // land, snow, water and cliffs, see smallElement()
        faces,  // of competitors: in windows only, never in the world
    };
    // All objects are gone through again after every save and whenever a competitor comes or goes. What is
    // as it was changes nothing here, and new faces cost nothing but the old faces.
    void noteObjectImages(std::string_view objectName, uint32_t firstImage, uint32_t count, ImagesOf kind);

    struct ImageOwner
    {
        std::string objectName;
        uint32_t localIndex;
    };
    std::optional<ImageOwner> ownerOf(uint32_t imageIndex);

    // The 2x version of an image: from the HD pack if it has one, otherwise the original with
    // every pixel doubled. Always a plain bitmap with transparency. Thread safe (the world is
    // painted in parallel columns). nullptr only if the image itself does not exist.
    const G1Element* hdElement(uint32_t imageIndex);
    // For the world seen from farther away and for pictures in windows: the one of the pack made half as
    // large, and half again for each zoom level. nullptr: draw the original. So a tower does not turn into
    // the old one when the player zooms out. Ground stays the original: it has the same colours in the
    // same shares, and making it smaller would take its grain away. Thread safe.
    const G1Element* smallElement(uint32_t imageIndex, uint8_t zoomLevel);
    // While one of these lives, this thread draws the original pictures. For everything that is measured on
    // pictures and becomes part of the game: it must be the same for a player without these packs.
    class OriginalPictures
    {
    public:
        OriginalPictures();
        ~OriginalPictures();
        OriginalPictures(const OriginalPictures&) = delete;
        OriginalPictures& operator=(const OriginalPictures&) = delete;
    };
    // What is really drawn for this number in the ordinary world: smallElement() or the original.
    const G1Element* shownElement(uint32_t imageIndex);
    // The new picture of an object image, twice as large. nullptr: no pack has one.
    const G1Element* newElement(uint32_t imageIndex);
    // The pixels of an original image, unpacked, row by row.
    void decodeImage(const G1Element& element, std::vector<uint8_t>& out);
    // Changes when objects are (re)loaded and image numbers get a new meaning.
    uint32_t imagesGeneration();
    // Doubled copy of an element that is not addressed by number (noise masks).
    const G1Element* hdElementOf(const G1Element* original);

    // Fill stages. The original shows a vehicle empty or loaded and nothing in between (trucks) or
    // one step at half load (seven wagons). Packs can hold one picture per ton for a loaded image;
    // these have no number of their own in the game, so loadImage() hands out numbers behind the
    // last object image. Drawing only: cargoFrame (saved, compared in multiplayer) stays as it is.
    //   shownImage: what the game would draw, returned when the pack has no stages for this image
    //   emptyImage / fullImage: the same rotation without and with the full load of this cargo
    // Only for sharp targets (rt.hd); numbers are good until objects are reloaded.
    uint32_t loadImage(uint32_t shownImage, uint32_t emptyImage, uint32_t fullImage, uint8_t quantity, uint8_t capacity);
    // The object image behind such a number (for bounds and visibility), the number itself otherwise.
    uint32_t objectImageOf(uint32_t imageIndex);

    // Soft light on the hills (28.12.2026). The game has one picture per slope, each lit evenly, so
    // every hill is a patchwork of light and dark diamonds. Here the average colour of a tile runs
    // towards that of its neighbours at each corner; the texture stays the game's own. These pictures
    // have numbers of their own, too, behind the fill stages.
    constexpr size_t kLandSlopes = 19;
    using LandTone = std::array<float, 3>; // red, green, blue
    using LandHeights = std::array<uint8_t, 4>; // of the corners: top, right, bottom, left as seen on the screen
    // One slope: many pictures show two triangles, a level one and a tilted one.
    struct LandSlope
    {
        std::array<LandTone, 4> quarters; // average colours beside the edges: top right, bottom right, bottom left, top left
        bool creased = false;             // two triangles ...
        bool across = false;              // ... one above the other, not side by side

        LandTone corner(size_t index) const; // where two quarters meet; order as in LandHeights
        bool isKnown() const { return quarters[0][0] > 0; }
    };
    // The slopes of a set of pictures, firstImage being the level one; heights: of each of them.
    const std::array<LandSlope, kLandSlopes>& landSlopes(uint32_t firstImage, const std::array<LandHeights, kLandSlopes>& heights);
    // corners: the colour wanted at each of them.
    uint32_t smoothLandImage(uint32_t imageIndex, const LandSlope& own, const LandHeights& height, const std::array<LandTone, 4>& corners);

    // Ground with patches of snow on it, both pictures of the same slope. covered: at each corner, 0 (no
    // snow) to full. The patches run on over the edges of the tile; place: which tile it is, counted from
    // the top corner of the screen to the left and to the right.
    uint32_t snowedLandImage(uint32_t ground, uint32_t snow, const LandHeights& height, const std::array<uint8_t, 4>& covered, uint8_t full, std::array<int32_t, 2> place);
    // nullptr if the number is not one of these.
    // A piece of road in the rain: darker, with puddles that go on from piece to piece. wet: 1..3,
    // pos: where its origin is on the screen, unscaled.
    uint32_t wetRoadImage(uint32_t image, uint8_t wet, int32_t posX, int32_t posY);

    // The destination board of a bus with the number of its line, only for the sharp world. Its origin is
    // the middle. Board and figures lie in the front of the bus, slanting with it, with soft edges: whole
    // pixels looked as if somebody had stuck them on.
    struct SignBoard
    {
        float width, height; // world units; 0: the picture of the bus has a dark board of its own
    };
    // The board, then the edges and the middle of its figures, which keep their colour at night.
    constexpr std::array<uint8_t, 8> kSignShades{ 10, 46, 47, 48, 49, 50, 51, 52 };
    // turn: where the front points on the screen, in steps of 2 degrees from straight down to the right;
    // rise: how steeply the bus climbs, its sine in 1/100, below 0 downhill (the front leans with it);
    // half: half a pixel to the right (1) and down (2); number 0: a dark board.
    uint32_t signImage(uint16_t number, int8_t turn, int8_t rise, uint8_t half, const SignBoard& board);
    // The background of such a sign: the rest of it shines at night. nullopt: the image is no sign.
    std::optional<uint8_t> signBackground(uint32_t imageIndex);

    // A part of a building with snow on everything that faces the sky.
    // depth: 1 a few patches .. kDeepRoofSnow all white.
    constexpr uint8_t kDeepRoofSnow = 6;
    enum class SnowOn : uint8_t
    {
        ground, // the first part of a building: its yard or garden
        roof,   // the last part of a house, and roofs of platforms
        works,  // a part of a factory, walls and all
        port,   // the same for ports and airports: their first picture is the one for the menu
    };
    uint32_t snowedHouseImage(uint32_t image, uint8_t depth, SnowOn on);
    // A tower draws the same storey again and again. A pack may hold more pictures of it, with the
    // number of the picture + 1000, + 2000 ...; they take turns. Only what is seen, never the game.
    // It may also hold whole other houses for an object: the same numbers + 10000, + 20000 ... (design 1, 2 ..),
    // each with storeys of its own. Then design 0 is a house of our own too, and seen from afar it is made
    // from the pack instead of the original. No design: the object has just its one house.
    uint32_t houseImage(uint32_t image, std::optional<uint32_t> design, uint32_t storey);
    // How many such houses the pack has for the object whose first picture this is. Those from
    // kFirstLandmark on (+ 500000 ..) are eye-catchers: a town shall have few of them.
    constexpr uint32_t kFirstLandmark = 50;
    struct HouseDesigns
    {
        uint8_t common = 0;
        uint8_t landmarks = 0;
    };
    HouseDesigns houseDesigns(uint32_t firstImage);
    const G1Element* landElement(uint32_t imageIndex);
    size_t landImageCount(); // made so far, for the log
    // Forgets those not in use when there are too many. Only between two pictures: they are in use while one is
    // painted. true: some are gone, and their numbers (from isLandImage() on) will be given to others.
    bool trimLandImages();
    bool isLandImage(uint32_t imageIndex);

    // Where a vehicle shines at night (28.12.2026): panes and lamps in a picture, from <object>.hdl next
    // to the pack, written by mods/hd-grafik/tools/lichtmaske.py. In pixels of the sharp world from the
    // reference point of the picture. Only the panes along the sides and the lamps turned to the viewer.
    struct PaneRun
    {
        int16_t x;
        int16_t y;
        uint8_t length;
        uint8_t shade; // 1: mirrors the sky by day, lit a little lighter
    };
    struct LampSpot
    {
        int16_t x;
        int16_t y;
        uint8_t kind; // 1 white, 2 red
        uint8_t size; // diameter in pixels
    };
    struct LightMask
    {
        std::vector<PaneRun> panes;
        std::vector<LampSpot> lamps;
        // Whether the file has lamps of this colour for the object at all, in whatever picture.
        bool whiteKnown = false;
        bool redKnown = false;
    };
    // nullptr if the object has no such file. Thread safe.
    const LightMask* lightMaskOf(uint32_t imageIndex);

    // At least one HD pack lies in the pack folder.
    bool packsInstalled();
    // Sharp world: packs are installed and it is switched on (config hd_world, view menu), or
    // OPENLOCO_HD=1/0 - read once per frame.
    bool enabled();
    // Extra screen pixels (1x) around entities for painting and invalidation while the sharp
    // world is on. Entity bounds come from the original images and are game state (saved,
    // compared in multiplayer), so they stay as they are; pack images may reach a pixel or
    // two further (RTMASTER +2 wide, VULCAN +2 high), and that rim was not repainted when
    // the vehicle moved or fell outside a paint column - the front of a bus flickered.
    int32_t entityMargin();
    // Folder with the pack files (<object>.hdp): OPENLOCO_HD_PACK, else "hd" next to the game.
    void setPackFolder(const std::string& folder);
    // Statistics for the log: images served from packs / doubled.
    std::pair<uint32_t, uint32_t> counts();

    // OPENLOCO_SPRITEDUMP=<name>[,<name>...] writes every sprite of these objects as palette
    // PNG plus a meta.txt (index, size, offsets, flags) to OPENLOCO_SPRITEDUMP_DIR (default:
    // a "spritedump" folder next to the screenshots). Runs once, as soon as a game is loaded.
    void dumpIfRequested();
}
