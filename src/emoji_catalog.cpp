#include "emoji_catalog.h"

#include <QCryptographicHash>
#include <QStringList>
#include <algorithm>

namespace {

static const QVector<EmojiEntry> kEmojis = {
    // ── Smileys & Emotion ──
    {"😀", "Grinning", "smile happy face joy grin", "Smileys"},
    {"😃", "Big Smile", "happy smile grin joy excited", "Smileys"},
    {"😄", "Happy", "smile laugh joy cheerful glad", "Smileys"},
    {"😁", "Beaming", "grin smile happy teeth cheese", "Smileys"},
    {"😆", "Laughing", "haha lol xd happy squint", "Smileys"},
    {"😅", "Sweat Smile", "phew relief awkward nervous laugh", "Smileys"},
    {"🤣", "ROFL", "laugh floor lol crying hilarious", "Smileys"},
    {"😂", "Joy", "tears laugh lol crying funny", "Smileys"},
    {"🙂", "Slight Smile", "smile ok nice calm", "Smileys"},
    {"🙃", "Upside Down", "sarcasm silly goofy ironic", "Smileys"},
    {"😉", "Wink", "wink flirt playful joke", "Smileys"},
    {"😊", "Blush", "happy warm shy cute smile", "Smileys"},
    {"😇", "Angel", "innocent halo bless saint good", "Smileys"},
    {"🥰", "In Love", "hearts adore love blush sweet", "Smileys"},
    {"😍", "Heart Eyes", "love crush adore wow heart", "Smileys"},
    {"🤩", "Star Struck", "excited amazed wow star eyes", "Smileys"},
    {"😘", "Kiss", "love heart blow kiss muah", "Smileys"},
    {"😋", "Yum", "delicious tasty food tongue", "Smileys"},
    {"😛", "Tongue", "silly playful joke blep", "Smileys"},
    {"😜", "Wink Tongue", "crazy playful joke silly", "Smileys"},
    {"🤪", "Zany", "wild crazy goofy funny", "Smileys"},
    {"🤑", "Money Face", "rich cash dollar profit", "Smileys"},
    {"🤗", "Hugging", "hug care warm embrace thanks", "Smileys"},
    {"🤭", "Oops", "giggle shy cover mouth surprise", "Smileys"},
    {"🤫", "Shush", "quiet secret silent hush shh", "Smileys"},
    {"🤔", "Thinking", "hmm wonder ponder think idea", "Smileys"},
    {"🫡", "Salute", "respect yes sir aye ok", "Smileys"},
    {"🤐", "Zipper", "secret quiet sealed lips", "Smileys"},
    {"🤨", "Raised Brow", "skeptical doubt sus really", "Smileys"},
    {"😐", "Neutral", "meh blank poker face", "Smileys"},
    {"😑", "Expressionless", "deadpan blank unimpressed", "Smileys"},
    {"😶", "Speechless", "silent mute blank no words", "Smileys"},
    {"😏", "Smirk", "smug sly clever grin", "Smileys"},
    {"😒", "Unamused", "annoyed side eye meh bored", "Smileys"},
    {"🙄", "Eye Roll", "whatever annoyed sarcasm sigh", "Smileys"},
    {"😬", "Grimace", "awkward cringe yikes oops", "Smileys"},
    {"😌", "Relieved", "calm peaceful chill zen", "Smileys"},
    {"😔", "Pensive", "sad down sorry thoughtful", "Smileys"},
    {"😪", "Sleepy", "tired drowsy nap sleepy", "Smileys"},
    {"🤤", "Drooling", "yum craving hungry want", "Smileys"},
    {"😴", "Sleeping", "zzz sleep bed tired rest", "Smileys"},
    {"😷", "Mask", "sick ill covid doctor health", "Smileys"},
    {"🤒", "Thermometer", "sick fever ill flu", "Smileys"},
    {"🤕", "Bandage", "hurt injured ouch pain", "Smileys"},
    {"🤢", "Nauseated", "sick gross ew disgust", "Smileys"},
    {"🤮", "Vomiting", "sick barf gross ew", "Smileys"},
    {"🤧", "Sneezing", "achoo cold allergy sick", "Smileys"},
    {"🥵", "Hot", "heat sweating summer spicy", "Smileys"},
    {"🥶", "Cold", "freezing ice winter chill", "Smileys"},
    {"🥴", "Woozy", "dizzy drunk tired confused", "Smileys"},
    {"😵", "Dizzy", "dead knocked out overwhelmed", "Smileys"},
    {"🤯", "Mind Blown", "boom shock amazed explode wow", "Smileys"},
    {"🤠", "Cowboy", "yeehaw hat western fun", "Smileys"},
    {"🥳", "Party", "celebrate birthday confetti yay", "Smileys"},
    {"🥸", "Disguise", "incognito glasses mustache spy", "Smileys"},
    {"😎", "Cool", "sunglasses chill awesome swag", "Smileys"},
    {"🤓", "Nerd", "glasses geek smart code study", "Smileys"},
    {"🧐", "Monocle", "inspect fancy curious examine", "Smileys"},
    {"😕", "Confused", "unsure puzzled huh", "Smileys"},
    {"😟", "Worried", "anxious concern stress", "Smileys"},
    {"🙁", "Frown", "sad slight frown unhappy", "Smileys"},
    {"😮", "Surprised", "oh wow shock open mouth", "Smileys"},
    {"😲", "Astonished", "shock omg amazed gasp", "Smileys"},
    {"😳", "Flushed", "embarrassed shy blush shock", "Smileys"},
    {"🥺", "Pleading", "puppy eyes please cute beg", "Smileys"},
    {"🥹", "Holding Tears", "touched proud emotional sweet", "Smileys"},
    {"😭", "Crying", "sob tears sad bawling", "Smileys"},
    {"😱", "Scream", "scared shock horror omg", "Smileys"},
    {"😤", "Triumph", "huff steam mad determined", "Smileys"},
    {"😡", "Angry", "mad rage furious red", "Smileys"},
    {"🤬", "Cursing", "swear angry mad symbols", "Smileys"},
    {"😈", "Devil", "evil smirk mischievous purple", "Smileys"},
    {"💀", "Skull", "dead rip lol skeleton", "Smileys"},
    {"☠️", "Crossbones", "danger pirate poison skull", "Smileys"},
    {"💩", "Poop", "shit crap funny fail", "Smileys"},
    {"🤡", "Clown", "joker silly circus fool", "Smileys"},
    {"👻", "Ghost", "spooky boo halloween spirit", "Smileys"},
    {"👽", "Alien", "ufo space et extraterrestrial", "Smileys"},
    {"🤖", "Robot", "bot ai machine automation", "Smileys"},
    {"👾", "Space Invader", "arcade retro game pixel", "Smileys"},
    {"🎃", "Pumpkin", "halloween spooky jack lantern", "Smileys"},

    // ── Hearts ──
    {"❤️", "Red Heart", "love like favorite heart red", "Hearts"},
    {"🧡", "Orange Heart", "love heart orange warm", "Hearts"},
    {"💛", "Yellow Heart", "love heart yellow friendship", "Hearts"},
    {"💚", "Green Heart", "love heart green nature", "Hearts"},
    {"💙", "Blue Heart", "love heart blue trust", "Hearts"},
    {"💜", "Purple Heart", "love heart purple", "Hearts"},
    {"🖤", "Black Heart", "love heart black dark", "Hearts"},
    {"🤍", "White Heart", "love heart white pure", "Hearts"},
    {"💔", "Broken Heart", "sad heartbreak break love", "Hearts"},
    {"💕", "Two Hearts", "love cute romance pink", "Hearts"},
    {"💖", "Sparkle Heart", "love shiny sparkle pink", "Hearts"},
    {"💘", "Cupid Heart", "love arrow valentine romance", "Hearts"},
    {"💯", "100", "hundred perfect score agree real", "Hearts"},
    {"💢", "Anger", "mad comic vein angry", "Hearts"},
    {"💥", "Boom", "explosion crash bang collide", "Hearts"},
    {"💫", "Dizzy Star", "sparkle shine magic star", "Hearts"},
    {"💦", "Sweat Drops", "water splash wet sweat", "Hearts"},
    {"💤", "Zzz", "sleep tired snoring rest", "Hearts"},

    // ── Hands & Gestures ──
    {"👍", "Thumbs Up", "ok yes good approve like +1", "Gestures"},
    {"👎", "Thumbs Down", "no bad dislike disapprove -1", "Gestures"},
    {"👏", "Clap", "applause bravo congrats well done", "Gestures"},
    {"🙌", "Raised Hands", "yay hooray praise celebrate", "Gestures"},
    {"👐", "Open Hands", "jazz hands welcome open", "Gestures"},
    {"🤲", "Palms Up", "please offer pray hold", "Gestures"},
    {"🤝", "Handshake", "deal agree partner welcome", "Gestures"},
    {"🙏", "Pray", "thanks please namaste grateful", "Gestures"},
    {"✌️", "Peace", "victory two v peace sign", "Gestures"},
    {"🤞", "Fingers Crossed", "luck hope wish fingers", "Gestures"},
    {"🤟", "Love You", "hand sign rock love", "Gestures"},
    {"🤘", "Rock On", "metal horns concert rock", "Gestures"},
    {"👌", "OK Hand", "perfect nice fine good", "Gestures"},
    {"🤌", "Pinched", "chef kiss italian what", "Gestures"},
    {"👈", "Point Left", "left arrow back finger", "Gestures"},
    {"👉", "Point Right", "right arrow next finger", "Gestures"},
    {"👆", "Point Up", "up above finger look", "Gestures"},
    {"👇", "Point Down", "down below finger look", "Gestures"},
    {"☝️", "One", "idea wait first index", "Gestures"},
    {"✋", "Raised Hand", "stop high five wait", "Gestures"},
    {"👋", "Wave", "hello hi bye hey greeting", "Gestures"},
    {"🤙", "Call Me", "shaka phone chill hang loose", "Gestures"},
    {"💪", "Flex", "strong muscle power gym work", "Gestures"},
    {"✍️", "Writing", "write pen note sign author", "Gestures"},
    {"🫶", "Heart Hands", "love support thanks care", "Gestures"},
    {"👀", "Eyes", "look watch see review checking", "Gestures"},
    {"🧠", "Brain", "smart think mind idea intelligence", "Gestures"},
    {"👑", "Crown", "king queen boss royal winner", "Gestures"},

    // ── Animals & Nature ──
    {"🐶", "Dog", "puppy pet cute animal", "Nature"},
    {"🐱", "Cat", "kitty pet meow animal", "Nature"},
    {"🐭", "Mouse", "rodent cute animal", "Nature"},
    {"🐹", "Hamster", "pet cute rodent", "Nature"},
    {"🐰", "Rabbit", "bunny cute easter animal", "Nature"},
    {"🦊", "Fox", "clever orange animal", "Nature"},
    {"🐻", "Bear", "teddy cute animal", "Nature"},
    {"🐼", "Panda", "cute bear bamboo china", "Nature"},
    {"🐨", "Koala", "cute australia bear", "Nature"},
    {"🐯", "Tiger", "cat wild stripes", "Nature"},
    {"🦁", "Lion", "king wild cat brave", "Nature"},
    {"🐸", "Frog", "pepo toad green pond", "Nature"},
    {"🐵", "Monkey", "ape cute primate", "Nature"},
    {"🙈", "See No Evil", "shy embarrassed monkey hide", "Nature"},
    {"🐧", "Penguin", "linux bird cold tux", "Nature"},
    {"🦅", "Eagle", "bird freedom fly", "Nature"},
    {"🦉", "Owl", "night wise bird", "Nature"},
    {"🐺", "Wolf", "dog wild moon", "Nature"},
    {"🐝", "Bee", "honey bug buzz insect", "Nature"},
    {"🐛", "Bug", "insect issue error software debug", "Nature"},
    {"🦋", "Butterfly", "insect pretty nature fly", "Nature"},
    {"🐢", "Turtle", "slow steady green shell", "Nature"},
    {"🐍", "Snake", "python reptile slither", "Nature"},
    {"🦖", "T-Rex", "dinosaur retro big", "Nature"},
    {"🐳", "Whale", "docker ocean big water", "Nature"},
    {"🦈", "Shark", "ocean fish jaws", "Nature"},
    {"🦄", "Unicorn", "magic startup rainbow horse", "Nature"},
    {"🌸", "Blossom", "flower pink spring sakura", "Nature"},
    {"🌹", "Rose", "flower red love", "Nature"},
    {"🌻", "Sunflower", "flower yellow bright sun", "Nature"},
    {"🌵", "Cactus", "desert plant green dry", "Nature"},
    {"🌲", "Evergreen", "tree forest pine nature", "Nature"},
    {"🌳", "Tree", "nature forest green", "Nature"},
    {"🍀", "Clover", "luck four leaf irish green", "Nature"},
    {"🍁", "Maple Leaf", "autumn fall canada leaf", "Nature"},
    {"🔥", "Fire", "hot lit flame burn trending", "Nature"},
    {"💧", "Droplet", "water tear blue rain", "Nature"},
    {"🌊", "Wave", "ocean sea water surf", "Nature"},
    {"⭐", "Star", "favorite rating gold shiny", "Nature"},
    {"🌟", "Glow Star", "shine sparkle bright star", "Nature"},
    {"✨", "Sparkles", "magic clean new shiny ai", "Nature"},
    {"⚡", "Zap", "lightning fast energy electric power", "Nature"},
    {"☀️", "Sun", "sunny bright day light", "Nature"},
    {"🌙", "Moon", "night crescent dark sleep", "Nature"},
    {"🌈", "Rainbow", "color pride sky happy", "Nature"},
    {"☁️", "Cloud", "weather sky server", "Nature"},
    {"❄️", "Snowflake", "cold winter ice freeze snow", "Nature"},
    {"🌍", "Earth", "globe world planet international", "Nature"},

    // ── Food & Drink ──
    {"🍎", "Apple", "fruit red mac healthy", "Food"},
    {"🍌", "Banana", "fruit yellow monkey", "Food"},
    {"🍓", "Strawberry", "fruit berry red sweet", "Food"},
    {"🍉", "Watermelon", "fruit summer melon", "Food"},
    {"🥑", "Avocado", "green healthy toast fruit", "Food"},
    {"🍋", "Lemon", "fruit yellow sour citrus", "Food"},
    {"🍇", "Grapes", "fruit wine purple", "Food"},
    {"🍕", "Pizza", "food slice cheese dinner", "Food"},
    {"🍔", "Burger", "food hamburger fast meal", "Food"},
    {"🍟", "Fries", "food potato snack fast", "Food"},
    {"🌮", "Taco", "food mexican dinner", "Food"},
    {"🍣", "Sushi", "food japanese fish rice", "Food"},
    {"🍜", "Ramen", "food noodle soup hot", "Food"},
    {"🍩", "Donut", "dessert sweet sugar snack", "Food"},
    {"🍪", "Cookie", "dessert sweet browser snack", "Food"},
    {"🎂", "Cake", "birthday party celebrate sweet", "Food"},
    {"🍫", "Chocolate", "candy sweet bar", "Food"},
    {"🍿", "Popcorn", "movie snack cinema watch", "Food"},
    {"☕", "Coffee", "cafe java morning drink espresso", "Food"},
    {"🍵", "Tea", "green drink cup calm", "Food"},
    {"🍺", "Beer", "drink pub cheers friday", "Food"},
    {"🍻", "Cheers", "beer toast celebrate drinks", "Food"},
    {"🥂", "Clink", "champagne toast celebrate party", "Food"},

    // ── Tech, Objects & Work ──
    {"💻", "Laptop", "computer code mac dev tech", "Tech"},
    {"🖥️", "Desktop", "monitor computer pc screen", "Tech"},
    {"⌨️", "Keyboard", "type code input mechanical", "Tech"},
    {"🖱️", "Mouse", "click computer pointer", "Tech"},
    {"📱", "Phone", "mobile smartphone app call", "Tech"},
    {"📡", "Satellite", "signal antenna radio network", "Tech"},
    {"🔋", "Battery", "power charge energy", "Tech"},
    {"🔌", "Plug", "power cable electric connect", "Tech"},
    {"💾", "Floppy", "save disk backup storage", "Tech"},
    {"📁", "Folder", "directory file open path", "Tech"},
    {"📂", "Open Folder", "directory file browse", "Tech"},
    {"📄", "Document", "file page paper doc", "Tech"},
    {"📝", "Memo", "note write edit todo doc", "Tech"},
    {"📋", "Clipboard", "copy paste list board", "Tech"},
    {"📌", "Pushpin", "pin save important mark", "Tech"},
    {"📎", "Paperclip", "attach file clip link", "Tech"},
    {"🔗", "Link", "url chain hyperlink connect", "Tech"},
    {"🔒", "Lock", "secure private password closed", "Tech"},
    {"🔓", "Unlock", "open access public", "Tech"},
    {"🔑", "Key", "password secret ssh auth token", "Tech"},
    {"🛡️", "Shield", "security protect safe guard", "Tech"},
    {"🔧", "Wrench", "tool fix config build settings", "Tech"},
    {"🔨", "Hammer", "build tool fix construct", "Tech"},
    {"⚙️", "Gear", "settings config options system", "Tech"},
    {"🧪", "Test Tube", "test experiment lab science", "Tech"},
    {"🔬", "Microscope", "inspect debug research science", "Tech"},
    {"📦", "Package", "box release build ship deploy", "Tech"},
    {"🏷️", "Tag", "label version release git", "Tech"},
    {"📊", "Bar Chart", "analytics stats data graph", "Tech"},
    {"📈", "Chart Up", "growth trend profit stonks", "Tech"},
    {"📉", "Chart Down", "drop loss decline", "Tech"},
    {"💡", "Light Bulb", "idea tip bright smart hint", "Tech"},
    {"🔍", "Search", "find magnify zoom look", "Tech"},
    {"📣", "Megaphone", "announce shout launch update", "Tech"},
    {"🔔", "Bell", "notification alert ring reminder", "Tech"},
    {"🔕", "Mute Bell", "dnd silent quiet off", "Tech"},
    {"📅", "Calendar", "date schedule event plan", "Tech"},
    {"⏰", "Alarm", "clock time wake reminder", "Tech"},
    {"⏳", "Hourglass", "wait loading pending time", "Tech"},
    {"⏱️", "Stopwatch", "timer speed benchmark fast", "Tech"},
    {"🎯", "Target", "goal focus bullseye hit", "Tech"},
    {"🏆", "Trophy", "win award champion gold", "Tech"},
    {"🥇", "1st Place", "gold medal winner best", "Tech"},
    {"🎉", "Tada", "party celebrate confetti launch hooray", "Tech"},
    {"🎊", "Confetti", "party celebrate yay", "Tech"},
    {"🎨", "Palette", "art theme design color style", "Tech"},
    {"🎵", "Music Note", "song audio sound melody", "Tech"},
    {"🎧", "Headphones", "audio listen music sound", "Tech"},
    {"🎮", "Game", "controller play video gaming", "Tech"},
    {"📷", "Camera", "photo picture snapshot", "Tech"},
    {"🎬", "Clapper", "video movie film record", "Tech"},
    {"📚", "Books", "read docs study library", "Tech"},
    {"💰", "Money Bag", "cash rich dollar pay", "Tech"},
    {"💳", "Card", "pay credit purchase buy", "Tech"},
    {"🗑️", "Trash", "delete remove bin clean", "Tech"},
    {"🧹", "Broom", "clean sweep tidy refactor", "Tech"},

    // ── Travel & Places ──
    {"🚀", "Rocket", "launch ship deploy fast space startup", "Travel"},
    {"✈️", "Airplane", "flight travel trip fly", "Travel"},
    {"🚗", "Car", "drive auto vehicle road", "Travel"},
    {"🚲", "Bicycle", "bike cycle ride eco", "Travel"},
    {"🏠", "House", "home main base", "Travel"},
    {"🏢", "Office", "work building company", "Travel"},
    {"🗺️", "Map", "world travel route guide", "Travel"},
    {"🧭", "Compass", "navigate explore direction", "Travel"},
    {"🏔️", "Mountain", "peak hike nature climb", "Travel"},
    {"🏖️", "Beach", "vacation sun sea sand", "Travel"},
    {"🏕️", "Camping", "tent nature forest outdoor", "Travel"},

    // ── Symbols & Arrows ──
    {"✅", "Check", "done ok pass yes success green", "Symbols"},
    {"☑️", "Check Box", "done yes select task", "Symbols"},
    {"❌", "Cross", "no fail wrong cancel error red", "Symbols"},
    {"❎", "Cross Mark", "no cancel close", "Symbols"},
    {"⚠️", "Warning", "alert caution danger notice", "Symbols"},
    {"🚫", "Prohibited", "block ban no forbidden stop", "Symbols"},
    {"🛑", "Stop", "halt stop sign red", "Symbols"},
    {"ℹ️", "Info", "information help detail", "Symbols"},
    {"❓", "Question", "help ask unknown what", "Symbols"},
    {"❗", "Exclamation", "important alert bang urgent", "Symbols"},
    {"➕", "Plus", "add new create", "Symbols"},
    {"➖", "Minus", "remove subtract delete", "Symbols"},
    {"♻️", "Recycle", "reuse green eco refresh", "Symbols"},
    {"🔄", "Refresh", "reload sync loop repeat", "Symbols"},
    {"➡️", "Arrow Right", "next forward go", "Symbols"},
    {"⬅️", "Arrow Left", "back previous", "Symbols"},
    {"⬆️", "Arrow Up", "top up increase", "Symbols"},
    {"⬇️", "Arrow Down", "bottom down decrease", "Symbols"},
    {"↗️", "Up Right", "external link open grow", "Symbols"},
    {"🆕", "NEW", "fresh new badge update", "Symbols"},
    {"🔴", "Red Circle", "dot live stop record", "Symbols"},
    {"🟠", "Orange Circle", "dot pending warn", "Symbols"},
    {"🟡", "Yellow Circle", "dot idle wait", "Symbols"},
    {"🟢", "Green Circle", "dot online ok active", "Symbols"},
    {"🔵", "Blue Circle", "dot info", "Symbols"},
    {"🟣", "Purple Circle", "dot", "Symbols"},
    {"⚫", "Black Circle", "dot dark", "Symbols"},
    {"⚪", "White Circle", "dot light", "Symbols"},
    {"🏳️", "White Flag", "surrender flag", "Symbols"},
    {"🏁", "Checkered Flag", "finish done race win", "Symbols"},
    {"🚩", "Red Flag", "warning bug issue flag", "Symbols"},
};

} // namespace

const QVector<EmojiEntry> &EmojiCatalog::all() {
    return kEmojis;
}

const QVector<EmojiCategory> &EmojiCatalog::categories() {
    static const QVector<EmojiCategory> kCategories = {
        {"Smileys", "Smileys & emotion", "\U000F01F5"},
        {"Gestures", "Hands & gestures", "\U000F0E47"},
        {"Nature", "Animals & nature", "\U000F032A"},
        {"Food", "Food & drink", "\U000F0176"},
        {"Travel", "Travel & places", "\U000F010B"},
        {"Tech", "Tech & objects", "\U000F0336"},
        {"Hearts", "Hearts & love", "\U000F02D5"},
        {"Symbols", "Symbols & flags", "\U000F023D"},
    };
    return kCategories;
}

QString EmojiCatalog::categoryTitle(const QString &categoryId) {
    for (const EmojiCategory &cat : categories()) {
        if (categoryId == QLatin1String(cat.id))
            return QString::fromUtf8(cat.title);
    }
    return {};
}

QString EmojiCatalog::stableId(const char *emojiUtf8) {
    const QByteArray hash = QCryptographicHash::hash(QByteArray(emojiUtf8), QCryptographicHash::Sha1).toHex().left(12);
    return QStringLiteral("emoji:%1").arg(QString::fromLatin1(hash));
}

QVector<int> EmojiCatalog::search(const QString &query, int maxResults, const QString &category) {
    const auto &items = all();
    QVector<int> out;
    if (maxResults <= 0 || items.isEmpty())
        return out;

    const QString trimmed = query.trimmed().toLower();
    if (trimmed.isEmpty()) {
        out.reserve(std::min(maxResults, static_cast<int>(items.size())));
        for (int i = 0; i < items.size() && out.size() < maxResults; ++i) {
            if (category.isEmpty() || category == QLatin1String(items.at(i).category))
                out.push_back(i);
        }
        return out;
    }

    const QStringList tokens = trimmed.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    struct Scored {
        int index;
        int score;
    };
    QVector<Scored> matches;
    matches.reserve(64);

    for (int i = 0; i < items.size(); ++i) {
        const EmojiEntry &e = items.at(i);
        if (!category.isEmpty() && category != QLatin1String(e.category))
            continue;
        const QString label = QString::fromUtf8(e.label).toLower();
        const QString kw = QString::fromUtf8(e.keywords).toLower();
        const QString cat = QString::fromUtf8(e.category).toLower();

        int total = 0;
        bool ok = true;
        for (const QString &tok : tokens) {
            if (label == tok)
                total += 220;
            else if (label.startsWith(tok))
                total += 160;
            else if (label.contains(tok))
                total += 110;
            else if (kw.contains(tok))
                total += 70;
            else if (cat.contains(tok))
                total += 35;
            else if (QString::fromUtf8(e.emoji) == tok)
                total += 250;
            else {
                ok = false;
                break;
            }
        }
        if (ok && total > 0)
            matches.push_back({i, total});
    }

    const int keep = std::min(maxResults, static_cast<int>(matches.size()));
    std::partial_sort(matches.begin(), matches.begin() + keep, matches.end(),
                      [](const Scored &a, const Scored &b) {
        if (a.score != b.score)
            return a.score > b.score;
        return a.index < b.index;
    });

    out.reserve(keep);
    for (int i = 0; i < keep; ++i)
        out.push_back(matches.at(i).index);
    return out;
}
