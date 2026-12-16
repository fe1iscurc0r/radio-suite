// SPDX-License-Identifier: AGPL-3.0-or-later
// 由 tools/upstream/make_scope_v2_fixtures.py 生成，勿手改。
// 字节 = rigplane 3.6.5 web/protocol.py:encode_scope_frame_v2 的输出
// （生产发帧路径：web/server.py:1950 ScopeHub(encoder=encode_scope_frame_v2)）
#pragma once

#include <cstdint>

namespace radio::spike::fixture {

inline constexpr int kScopeV2HeaderSize = 56;

inline constexpr unsigned char kRaw_kRadioMain[] = {
    2, 0, 2, 11, 0, 0, 8, 0, 7, 0, 0, 0, 112, 17, 1, 0, 123, 104, 229, 207, 139, 1, 0, 0, 0, 0, 0, 0, 168, 203, 104, 65, 0, 0, 0, 0, 56, 156, 124, 65, 0, 0, 0, 0, 240, 179, 106, 65, 0, 0, 0, 0, 108, 70, 107, 65, 105, 99, 55, 54, 49, 48, 45, 109, 97, 105, 110, 0, 32, 64, 96, 128, 160, 255, 16
};
inline constexpr int kLen_kRadioMain = 75;

inline constexpr unsigned char kRaw_kMetaOnly[] = {
    2, 0, 1, 11, 0, 0, 4, 0, 3, 0, 0, 0, 1, 0, 0, 0, 255, 255, 255, 255, 255, 255, 255, 255, 0, 0, 0, 0, 168, 203, 104, 65, 0, 0, 0, 0, 56, 156, 124, 65, 0, 0, 0, 0, 240, 179, 106, 65, 0, 0, 0, 0, 108, 70, 107, 65, 105, 99, 55, 54, 49, 48, 45, 109, 97, 105, 110
};
inline constexpr int kLen_kMetaOnly = 67;

inline constexpr unsigned char kRaw_kAudioFft[] = {
    2, 1, 2, 5, 255, 255, 6, 0, 0, 0, 0, 0, 255, 255, 255, 255, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 112, 199, 64, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 112, 199, 64, 102, 102, 116, 45, 49, 1, 2, 3, 4, 5, 6
};
inline constexpr int kLen_kAudioFft = 67;

}  // namespace radio::spike::fixture
