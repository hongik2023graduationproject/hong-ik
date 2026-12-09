#include "runtime/io_interface.h"
#include <gtest/gtest.h>

class IOContextTest : public ::testing::Test {};

TEST_F(IOContextTest, CreateConsoleIO) {
    auto ctx = IOContext::CreateConsoleIO();
    EXPECT_TRUE(ctx.print != nullptr);
    EXPECT_TRUE(ctx.input != nullptr);
    EXPECT_TRUE(ctx.fileRead != nullptr);
    EXPECT_TRUE(ctx.fileWrite != nullptr);
}

TEST_F(IOContextTest, CreateWebIO) {
    auto ctx = IOContext::CreateWebIO();
    EXPECT_TRUE(ctx.print != nullptr);
    EXPECT_TRUE(ctx.input != nullptr);
    EXPECT_TRUE(ctx.fileRead != nullptr);
    EXPECT_TRUE(ctx.fileWrite != nullptr);
}

TEST_F(IOContextTest, WebIOInputReturnsEmpty) {
    auto ctx = IOContext::CreateWebIO();
    EXPECT_EQ(ctx.input("프롬프트"), "");
}

TEST_F(IOContextTest, WebIOFileReadThrows) {
    auto ctx = IOContext::CreateWebIO();
    EXPECT_THROW(ctx.fileRead("test.txt"), std::runtime_error);
}

TEST_F(IOContextTest, WebIOFileWriteThrows) {
    auto ctx = IOContext::CreateWebIO();
    EXPECT_THROW(ctx.fileWrite("test.txt", "내용"), std::runtime_error);
}

TEST_F(IOContextTest, CustomCallbacks) {
    IOContext ctx;
    std::string captured;

    ctx.print = [&captured](const std::string& text) {
        captured += text;
    };

    ctx.print("hello");
    ctx.print(" world");
    EXPECT_EQ(captured, "hello world");
}

TEST_F(IOContextTest, CustomInputCallback) {
    IOContext ctx;
    ctx.input = [](const std::string& prompt) -> std::string {
        return "사용자 입력";
    };

    EXPECT_EQ(ctx.input("프롬프트"), "사용자 입력");
}

TEST_F(IOContextTest, DefaultCallbacksAreNull) {
    IOContext ctx;
    EXPECT_TRUE(ctx.print == nullptr);
    EXPECT_TRUE(ctx.input == nullptr);
    EXPECT_TRUE(ctx.fileRead == nullptr);
    EXPECT_TRUE(ctx.fileWrite == nullptr);
}

