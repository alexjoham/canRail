#include <unity.h>

#include "protocol/can/can_codec.hpp"

#include <variant>

using can_rail::protocol::ProtocolError;
using can_rail::protocol::can::CanCodec;
using can_rail::protocol::can::CanCommand;
using can_rail::protocol::can::CanFrame;
using can_rail::protocol::can::CanId;
using can_rail::protocol::can::CanMessage;
using can_rail::protocol::can::MfxVerify;

void test_mfx_verify_decodes_request_negative_and_positive_response() {
    const CanId requestId{0, CanCommand::MfxVerify, false, 0x0300};
    const CanId responseId{0, CanCommand::MfxVerify, true, 0x0300};
    const CanFrame requestFrame{
        .identifier = requestId.encode(),
        .length = 6,
        .data = {0xFF, 0xFA, 0x8C, 0x43, 0x00, 0x05, 0x00, 0x00},
    };
    const CanFrame positiveResponseFrame{
        .identifier = responseId.encode(),
        .length = 7,
        .data = {0xFF, 0xFA, 0x8C, 0x43, 0x00, 0x05, 0xD1, 0x00},
    };

    const auto request = CanCodec::decode(requestFrame);
    const auto positiveResponse = CanCodec::decode(positiveResponseFrame);

    TEST_ASSERT_TRUE(request);
    TEST_ASSERT_TRUE(positiveResponse);
    TEST_ASSERT_FALSE(std::get<MfxVerify>(request.value().payload).askRatio.has_value());
    TEST_ASSERT_EQUAL_UINT16(5, std::get<MfxVerify>(positiveResponse.value().payload).mfxSid);
    TEST_ASSERT_EQUAL_UINT8(0xD1,
                            std::get<MfxVerify>(positiveResponse.value().payload).askRatio.value());
}

void test_mfx_verify_encodes_request_and_positive_response() {
    const CanId requestId{0, CanCommand::MfxVerify, false, 0x0300};
    const CanId responseId{0, CanCommand::MfxVerify, true, 0x0300};
    const CanMessage request{.id = requestId, .payload = MfxVerify{0xFFFA8C43, 5, {}}};
    const CanMessage response{.id = responseId, .payload = MfxVerify{0xFFFA8C43, 5, 0xD1}};

    const auto requestFrame = CanCodec::encode(request);
    const auto responseFrame = CanCodec::encode(response);

    TEST_ASSERT_TRUE(requestFrame);
    TEST_ASSERT_TRUE(responseFrame);
    TEST_ASSERT_EQUAL_UINT8(6, requestFrame.value().length);
    TEST_ASSERT_EQUAL_UINT8(7, responseFrame.value().length);
    TEST_ASSERT_EQUAL_UINT8(0xD1, responseFrame.value().data[6]);
}

void test_mfx_verify_rejects_wrong_length_and_request_ask_ratio() {
    const CanId requestId{0, CanCommand::MfxVerify, false, 0x0300};
    const CanFrame invalidLength{.identifier = requestId.encode(), .length = 5};
    const CanMessage invalidRequest{.id = requestId, .payload = MfxVerify{0xFFFA8C43, 5, 0xD1}};

    const auto decoded = CanCodec::decode(invalidLength);
    const auto encoded = CanCodec::encode(invalidRequest);

    TEST_ASSERT_FALSE(decoded);
    TEST_ASSERT_EQUAL(static_cast<int>(ProtocolError::InvalidDataLength),
                      static_cast<int>(decoded.error()));
    TEST_ASSERT_FALSE(encoded);
    TEST_ASSERT_EQUAL(static_cast<int>(ProtocolError::InvalidEnumValue),
                      static_cast<int>(encoded.error()));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_mfx_verify_decodes_request_negative_and_positive_response);
    RUN_TEST(test_mfx_verify_encodes_request_and_positive_response);
    RUN_TEST(test_mfx_verify_rejects_wrong_length_and_request_ask_ratio);
    return UNITY_END();
}
