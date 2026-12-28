#include "rpy/th06.h"
#include "crypt.h"
#include "kaitai/kaitaistream.h"
#include "ksy/th06.h"
#include "proto/th06.pb.h"
#include "proto/thdef.pb.h"
#include "proto/parse_result.pb.h"
#include "msgutils.h"
#include <google/protobuf/timestamp.pb.h>

using namespace thrpy;

static const size_t KEY_OFFSET = 14;
static const size_t CRYPT_OFFSET = 15;
static const size_t KEY_OFFSET_NC = 0x12;
static const size_t CRYPT_OFFSET_NC = 0x13;

static th06::Version get_version(const RpyBuf* buf, bool unpacked) {
    if (buf->size < 6)
        return th06::VER_UNKNOWN;

    // Get file version
    uint16_t version = *(uint16_t*)(buf->data + 4);
    if (version == 0x0102) // Original
        return th06::VER_102;
    else if (version == 0x0103) // Classic
        return th06::VER_103;
    else if (version >= 0x0200) {
        // This version can only be obtained after unpacking the replay
        // This is only used for determining the correct parsers
        // No need to worry about exact version
        if (!unpacked)
            return th06::VER_108;

        if (buf->size < 0x44)
            return th06::VER_UNKNOWN;

        uint32_t version_display = *(uint32_t*)(buf->data + 0x40);
        switch (version_display) {
            case 0x00090001: // New Classic 1.09
                return th06::VER_109;
            case 0x00080001: // New Classic 1.08
                return th06::VER_108;
            default:
                return th06::VER_UNKNOWN;
        }
    } else if (version >= 0x010F) // New Classic 1.07
        return th06::VER_107;

    // Rip replay
    return th06::VER_UNKNOWN;
}

static th06::Edition get_edition(const th06::Version version) {
    switch (version) {
        case th06::VER_102:
            return th06::EDITION_ORIGINAL;
        case th06::VER_103:
            return th06::EDITION_CLASSIC;
        case th06::VER_107:
        case th06::VER_108:
        case th06::VER_109:
            return th06::EDITION_NEW_CLASSIC;
        default:
            return th06::EDITION_UNKNOWN;
    }    
}

static size_t unpack_o(RpyBuf* buf) {
    if (!buf || buf->size < CRYPT_OFFSET)
        return 0;

    rpy_decrypt06(
        buf->data + CRYPT_OFFSET,
        buf->size - CRYPT_OFFSET,
        buf->data[KEY_OFFSET]
    );
    return buf->size;
}

static size_t pack_o(RpyBuf* buf) {
    if (!buf || buf->size < CRYPT_OFFSET)
        return 0;

    rpy_encrypt06(
        buf->data + CRYPT_OFFSET,
        buf->size - CRYPT_OFFSET,
        buf->data[KEY_OFFSET]
    );
    return buf->size;
}

static size_t unpack_nc(RpyBuf* buf) {
    if (!buf || buf->size < CRYPT_OFFSET_NC)
        return 0;

    rpy_decrypt06(
        buf->data + CRYPT_OFFSET_NC,
        buf->size - CRYPT_OFFSET_NC,
        buf->data[KEY_OFFSET_NC]
    );

    return buf->size;
}

static size_t pack_nc(RpyBuf* buf) {
    if (!buf || buf->size < CRYPT_OFFSET_NC)
        return 0;

    rpy_encrypt06(
        buf->data + CRYPT_OFFSET_NC,
        buf->size - CRYPT_OFFSET_NC,
        buf->data[KEY_OFFSET_NC]
    );
    return buf->size;
}

static size_t unpack(RpyBuf* buf) {
    size_t (*unpack_fn)(RpyBuf*);
    switch (get_version(buf, false)) {
        case th06::VER_102:
        case th06::VER_103:
            unpack_fn = unpack_o;
            break;
        case th06::VER_107:
        case th06::VER_108:
        case th06::VER_109:
            unpack_fn = unpack_nc;
            break;
        default:
            return 0;
    }
    return unpack_fn(buf);
}

static size_t pack(RpyBuf* buf) {
    size_t (*pack_fn)(RpyBuf*);
    switch (get_version(buf, false)) {
        case th06::VER_102:
        case th06::VER_103:
            pack_fn = pack_o;
            break;
        case th06::VER_107:
        case th06::VER_108:
        case th06::VER_109:
            pack_fn = pack_nc;
            break;
        default:
            return 0;
    }
    return pack_fn(buf);
}

static void set_date(th06::ReplayData* msg, const std::string& date) {
    google::protobuf::Timestamp* t = new google::protobuf::Timestamp(
        date_to_timestamp(date, "%D")
    );
    msg->set_allocated_timestamp(t);
}

static void parse_replay_header_original(th06::ReplayData* msg, const void* data) {
    const body_th06_t* body = reinterpret_cast<const body_th06_t*>(data);
    set_date(msg, body->date());
    msg->set_shot(static_cast<th06::Shot>(body->shot()));
    msg->set_difficulty(static_cast<thdef::Difficulty>(body->difficulty()));
    msg->set_score(body->score());
    msg->set_name(body->name());
    msg->set_slowdown(body->slowdown());
}

static void parse_replay_header_classic(th06::ReplayData* msg, const void* data) {
    const body_th06c_t* body = reinterpret_cast<const body_th06c_t*>(data);
    set_date(msg, body->date());
    msg->set_shot(static_cast<th06::Shot>(body->shot()));
    msg->set_difficulty(static_cast<thdef::Difficulty>(body->difficulty()));
    msg->set_score(body->score());
    msg->set_name(body->name());
    msg->set_slowdown(body->slowdown());
}

static void parse_replay_header_new_classic_v107(th06::ReplayData* msg, const void* data) {
    const body_th06nc_v107_t* body = reinterpret_cast<const body_th06nc_v107_t*>(data);
    set_date(msg, body->date());
    msg->set_shot(static_cast<th06::Shot>(body->shot()));
    th06::Mode mode = static_cast<th06::Mode>(body->mode());
    if (mode == th06::Mode::MODE_SPELL_PRACTICE)
        msg->set_spell_card_id(body->spell_card_id());
    else
        msg->set_difficulty(static_cast<thdef::Difficulty>(body->difficulty()));
    msg->set_mode(mode);
    msg->set_score(body->score());
    msg->set_name(body->name());
    msg->set_slowdown(body->slowdown());
}

static void parse_replay_header_new_classic_v108(th06::ReplayData* msg, const void* data) {
    const body_th06nc_v108_t* body = reinterpret_cast<const body_th06nc_v108_t*>(data);
    set_date(msg, body->date());
    msg->set_shot(static_cast<th06::Shot>(body->shot()));
    th06::Mode mode = static_cast<th06::Mode>(body->mode());
    if (mode == th06::Mode::MODE_SPELL_PRACTICE)
        msg->set_spell_card_id(body->spell_card_id());
    else
        msg->set_difficulty(static_cast<thdef::Difficulty>(body->difficulty()));
    msg->set_mode(mode);
    msg->set_score(body->score());
    msg->set_name(body->name());
    msg->set_slowdown(body->slowdown());
}

static void parse_stage_header_original(th06::ReplayData* msg, const void* data) {
    const body_th06_t* body = reinterpret_cast<const body_th06_t*>(data);
    for (size_t i = 0; i < body->stage_offsets()->size(); i++) {
        const auto sh = (*body->stage_offsets())[i]->stage_header();
        if (sh == nullptr)
            continue;

        th06::StageData* stage_msg = msg->add_stages();
        stage_msg->set_stage(static_cast<thdef::Stage>(i));
        stage_msg->set_score(sh->score());
        stage_msg->set_seed(sh->seed());
        stage_msg->set_lives(sh->lives());
        stage_msg->set_bombs(sh->bombs());
        stage_msg->set_power(sh->power());
        stage_msg->set_rank(sh->rank());
    }
}

static void parse_stage_header_classic(th06::ReplayData* msg, const void* data) {
    const body_th06c_t* body = reinterpret_cast<const body_th06c_t*>(data);
    for (size_t i = 0; i < body->stage_offsets()->size(); i++) {
        const auto sh = (*body->stage_offsets())[i]->stage_header();
        if (sh == nullptr)
            continue;

        th06::StageData* stage_msg = msg->add_stages();
        stage_msg->set_stage(static_cast<thdef::Stage>(i));
        stage_msg->set_score(sh->score());
        stage_msg->set_seed(sh->seed());
        stage_msg->set_lives(sh->lives());
        stage_msg->set_bombs(sh->bombs());
        stage_msg->set_power(sh->power());
        stage_msg->set_rank(sh->rank());
    }
}

static void parse_stage_header_new_classic_v107(th06::ReplayData* msg, const void* data) {
    const body_th06nc_v107_t* body = reinterpret_cast<const body_th06nc_v107_t*>(data);
    for (size_t i = 0; i < body->stage_offsets()->size(); i++) {
        const auto sh = (*body->stage_offsets())[i]->stage_header();
        if (sh == nullptr)
            continue;

        th06::StageData* stage_msg = msg->add_stages();
        stage_msg->set_stage(static_cast<thdef::Stage>(i));
        stage_msg->set_score(sh->score());
        stage_msg->set_seed(sh->seed());
        stage_msg->set_lives(sh->lives());
        stage_msg->set_bombs(sh->bombs());
        stage_msg->set_power(sh->power());
    }
}

static void parse_stage_header_new_classic_v108(th06::ReplayData* msg, const void* data) {
    const body_th06nc_v108_t* body = reinterpret_cast<const body_th06nc_v108_t*>(data);
    for (size_t i = 0; i < body->stage_offsets()->size(); i++) {
        const auto sh = (*body->stage_offsets())[i]->stage_header();
        if (sh == nullptr)
            continue;

        th06::StageData* stage_msg = msg->add_stages();
        stage_msg->set_stage(static_cast<thdef::Stage>(i));
        stage_msg->set_score(sh->score());
        stage_msg->set_seed(sh->seed());
        stage_msg->set_lives(sh->lives());
        stage_msg->set_bombs(sh->bombs());
        stage_msg->set_power(sh->power());
    }
}

static bool parse(const RpyBuf* buf, const RpyParseOptions* option) {
    std::string s(reinterpret_cast<char*>(buf->data), buf->size);
    kaitai::kstream ks(s);
    th06_t kd(&ks);
    th06::ReplayData msg;
    void (*parse_replay_header)(th06::ReplayData*, const void*);
    void (*parse_stage_header)(th06::ReplayData*, const void*);

    th06::Version version = get_version(buf, true);
    switch (version) {
        case th06::VER_102:
            parse_replay_header = parse_replay_header_original;
            parse_stage_header = parse_stage_header_original;
            break;
        case th06::VER_103:
            parse_replay_header = parse_replay_header_classic;
            parse_stage_header = parse_stage_header_classic;
            break;
        case th06::VER_107:
            parse_replay_header = parse_replay_header_new_classic_v107;
            parse_stage_header = parse_stage_header_new_classic_v107;
            break;
        case th06::VER_108:
        case th06::VER_109:
            parse_replay_header = parse_replay_header_new_classic_v108;
            parse_stage_header = parse_stage_header_new_classic_v108;
            break;
        default:
            return false;
    }

    if (option != nullptr && option->include_replay_header) {
        msg.set_game(thdef::GameId::TH06);
        msg.set_edition(get_edition(version));
        msg.set_version(version);
        parse_replay_header(&msg, kd.body());
    }
    if (option != nullptr && option->include_stage_header)
        parse_stage_header(&msg, kd.body());

    ParseResult res;
    res.set_allocated_result06(&msg);
    bool success = msg_write(res, option != nullptr ? option->outfile : nullptr);
    msg = *res.release_result06();
    return success;
}

void rpy_th06(Rpy* rpy) {
    if (!rpy)
        return;
    rpy->gamecode = TH06;
    rpy->unpack_fn = unpack;
    rpy->pack_fn = pack;
    rpy->parse_fn = parse;
}
