/*
 * Copyright (c) 2026 Roman Kirsanov
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include <cstdint>
#include <string>
#include <vector>
#include <Rocket/Paint/Image.hpp>
#include <gtest/gtest.h>

using namespace Rocket;

static std::uint8_t const _redBluePng[] = {
    0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D, 0x49, 0x48, 0x44, 0x52,
    0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x01, 0x08, 0x06, 0x00, 0x00, 0x00, 0xF4, 0x22, 0x7F,
    0x8A, 0x00, 0x00, 0x00, 0x0E, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9C, 0x63, 0xF8, 0xCF, 0xC0, 0x00,
    0x42, 0xFF, 0x01, 0x0F, 0xF9, 0x03, 0xFD, 0x85, 0x11, 0x99, 0x76, 0x00, 0x00, 0x00, 0x00, 0x49,
    0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82
};

TEST(Image, DecodesAnImageFileHeldInMemory) {
    auto const image = Image(_redBluePng, sizeof(_redBluePng));
    auto pixels = std::vector<std::uint8_t>();

    image.getData(pixels);

    EXPECT_EQ(image.getSize(), Vec2(2.0f, 1.0f));
    EXPECT_EQ(pixels, (std::vector<std::uint8_t>{ 255, 0, 0, 255, 0, 0, 255, 255 }));
}

TEST(Image, RefusesBytesThatAreNotAnImage) {
    std::uint8_t const bytes[] = { 1, 2, 3, 4 };
    auto message = std::string();

    try {
        Image(bytes, sizeof(bytes));
    } catch (std::exception const& e) {
        message = e.what();
    }

    EXPECT_EQ(message.starts_with("Failed to "), true);
    EXPECT_NE(message.find("image data"), std::string::npos);
}
