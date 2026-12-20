#include "app/PlaylistIcons.h"

namespace patsgui {

namespace {
const char *const kIcons[kPlaylistIconCount] = {
    "images", "controller", "joystick", "dpad", "tv", "pc-display-horizontal", "cpu", "puzzle",
    "boxing-glove", "dice-5", "suit-spade", "bullseye", "trophy", "rocket", "lightning-charge", "fire",
    "stars", "magic", "gem", "heart", "house-heart", "emoji-smile", "people", "person",
    "clock", "hourglass", "flag", "bookmark", "collection", "book", "music-note-beamed", "headphones",
    "film", "camera", "palette", "pencil", "mortarboard", "lightbulb", "key", "shield-check",
    "ticket-perforated", "pin-map", "globe", "car-front", "airplane", "balloon", "tree", "moon",
    "sun", "bug", "robot", "emoji-sunglasses", "emoji-laughing", "emoji-heart-eyes", "emoji-dizzy", "emoji-angry",
    "crosshair", "crosshair2", "shield", "hammer", "tools", "magnet", "rocket-takeoff", "airplane-engines",
    "bicycle", "bus-front", "truck", "train-front", "scooter", "speedometer2", "stopwatch", "award",
    "patch-check", "bookmark-star", "star-half", "suit-heart", "suit-diamond", "suit-club", "dice-1", "dice-3",
    "dice-6", "usb-drive", "disc", "cassette", "vinyl", "speaker", "boombox", "mic-fill",
    "projector", "laptop", "phone", "cup-hot", "cookie", "gift", "cake", "balloon-heart",
    "flower1", "cloud-lightning", "snow", "droplet", "moon-stars", "sunrise", "umbrella", "compass",
    "map", "binoculars", "puzzle-fill", "brush", "book-half", "building", "house-door", "lock",
    "eye", "hand-thumbs-up", "heart-pulse", "capsule", "alarm", "infinity", "vr", "headset-vr",
    "box-seam", "emoji-neutral", "emoji-smile-upside-down", "emoji-wink", "emoji-frown", "emoji-expressionless", "emoji-kiss", "emoji-astonished",
    "emoji-tear", "dice-2", "dice-4", "suit-spade-fill", "suit-heart-fill", "suit-diamond-fill", "suit-club-fill", "lightning-fill",
    "speedometer", "stopwatch-fill", "trophy-fill", "award-fill", "ev-front", "fuel-pump", "sign-stop", "cone-striped",
    "tornado", "wind", "cloud", "cloud-rain", "thermometer-snow", "brightness-high-fill", "moon-fill", "sun-fill",
    "fan", "flower2", "flower3", "tree-fill", "leaf", "lamp", "egg-fried", "cup-straw",
    "basket", "cart", "bag", "tag", "tags", "gift-fill", "cake2", "pin-angle",
    "pin-map-fill", "geo-alt", "compass-fill", "signpost", "map-fill", "rulers", "vector-pen", "pen",
    "brush-fill", "palette2", "easel", "image", "image-fill", "camera-reels", "camera-video", "headset",
    "speaker-fill", "music-note", "music-note-list", "vinyl-fill", "cassette-fill", "disc-fill", "usb-drive-fill", "hdd",
    "triangle", "circle", "square", "diamond", "pentagon", "hexagon", "heptagon", "octagon",
    "triangle-fill", "circle-fill", "square-fill", "diamond-fill", "pentagon-fill", "hexagon-fill", "heptagon-fill", "octagon-fill",
    "triangle-half", "circle-half", "square-half", "diamond-half", "pentagon-half", "hexagon-half", "heptagon-half", "octagon-half",
};
}  // namespace

const char *const *playlistIcons() { return kIcons; }

int playlistIconIndex(const std::string &name) {
    for (int i = 0; i < kPlaylistIconCount; ++i)
        if (name == kIcons[i]) return i;
    return -1;
}

}  // namespace patsgui
