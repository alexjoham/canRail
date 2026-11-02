#include "protocol/can/can_codec.hpp"

#include "protocol/common/byte_reader.hpp"
#include "protocol/common/byte_writer.hpp"

namespace can_rail::protocol::can {

namespace {

constexpr std::uint8_t TrainSpeedLength = 6;
constexpr std::uint8_t TrainSpeedQueryLength = 4;
constexpr std::uint8_t TrainDirectionLength = 5;
constexpr std::uint8_t TrainDirectionQueryLength = 4;
constexpr std::uint8_t TrainFunctionLength = 6;
constexpr std::uint8_t SystemCommandLength = 5;
constexpr std::uint8_t SystemTrainDataProtocolLength = 6;
constexpr std::uint8_t SystemSwitchingTimeLength = 7;
constexpr std::uint8_t SystemTrackProtocolActivateLength = 6;
constexpr std::uint8_t SystemMfxNewRegistrationCounterLength = 7;
constexpr std::uint8_t SystemOverloadLength = 6;
constexpr std::uint8_t SystemStatusQueryLength = 6;
constexpr std::uint8_t SystemStatusResponseLength = 8;
constexpr std::uint8_t TrainFunctionQueryLength = 5;
constexpr std::uint8_t StatusDataQueryLength = 5;
constexpr std::uint8_t StatusDataResponseLength = 6;
constexpr std::uint8_t StatusDataStreamLength = 8;
constexpr std::uint8_t ReadConfigRequestLength = 7;
constexpr std::uint8_t ReadConfigMissingValueLength = 6;
constexpr std::uint8_t ReadConfigResponseLength = 7;
constexpr std::uint8_t WriteConfigLength = 8;
constexpr std::uint8_t AccessoriesSwitchDefaultLength = 6;
constexpr std::uint8_t AccessoriesSwitchTimedLength = 8;
constexpr std::uint8_t LocDiscoveryProtocolLength = 1;
constexpr std::uint8_t LocDiscoveryAddressLength = 5;
constexpr std::uint8_t LocDiscoveryAskRatioLength = 6;
constexpr std::uint8_t MfxBindLength = 6;
constexpr std::uint8_t MfxVerifyRequestLength = 6;
constexpr std::uint8_t MfxVerifyResponseLength = 7;

bool isValidReadConfigAddress(std::uint8_t cvIndex, std::uint16_t cvNumber) {
    return cvIndex <= 63 && cvNumber <= 1023;
}

std::uint8_t encodeReadConfigAddress(std::uint8_t cvIndex, std::uint16_t cvNumber) {
    return static_cast<std::uint8_t>((cvIndex << 2) | (cvNumber >> 8));
}

bool isValidWriteConfigFlags(std::uint8_t flags) {
    return flags <= 3;
}

Result<CanMessage> decodeTrainSpeed(const CanId &id, const CanFrame &frame) {
    if (frame.length != TrainSpeedLength && frame.length != TrainSpeedQueryLength) {
        return Result<CanMessage>::failure(ProtocolError::InvalidDataLength);
    }

    ::can_rail::protocol::ByteReader reader(frame.data.data(), frame.length);
    const auto locomotiveUid = reader.readU32BigEndian();
    if (!locomotiveUid) {
        return Result<CanMessage>::failure(ProtocolError::BufferTooShort);
    }

    if (frame.length == TrainSpeedQueryLength) {
        return Result<CanMessage>::success(CanMessage{id, TrainSpeed{locomotiveUid.value(), {}}});
    }

    const auto speed = reader.readU16BigEndian();
    if (!speed) {
        return Result<CanMessage>::failure(ProtocolError::BufferTooShort);
    }

    return Result<CanMessage>::success(
        CanMessage{id, TrainSpeed{locomotiveUid.value(), speed.value()}});
}

Result<CanMessage> decodeTrainDirection(const CanId &id, const CanFrame &frame) {
    if (frame.length != TrainDirectionLength && frame.length != TrainDirectionQueryLength) {
        return Result<CanMessage>::failure(ProtocolError::InvalidDataLength);
    }

    ::can_rail::protocol::ByteReader reader(frame.data.data(), frame.length);
    const auto locomotiveUid = reader.readU32BigEndian();
    if (!locomotiveUid) {
        return Result<CanMessage>::failure(ProtocolError::BufferTooShort);
    }

    if (frame.length == TrainDirectionQueryLength) {
        return Result<CanMessage>::success(
            CanMessage{id, TrainDirection{locomotiveUid.value(), {}}});
    }

    const auto direction = reader.readU8();
    if (!direction) {
        return Result<CanMessage>::failure(ProtocolError::BufferTooShort);
    }
    if (direction.value() > static_cast<std::uint8_t>(Direction::Change)) {
        return Result<CanMessage>::failure(ProtocolError::InvalidEnumValue);
    }

    return Result<CanMessage>::success(CanMessage{
        id, TrainDirection{locomotiveUid.value(), static_cast<Direction>(direction.value())}});
}

Result<CanMessage> decodeTrainFunction(const CanId &id, const CanFrame &frame) {
    if (frame.length != TrainFunctionLength && frame.length != TrainFunctionQueryLength) {
        return Result<CanMessage>::failure(ProtocolError::InvalidDataLength);
    }

    ::can_rail::protocol::ByteReader reader(frame.data.data(), frame.length);
    const auto locomotiveUid = reader.readU32BigEndian();
    const auto functionNumber = reader.readU8();
    if (!locomotiveUid || !functionNumber) {
        return Result<CanMessage>::failure(ProtocolError::BufferTooShort);
    }
    if (functionNumber.value() > 31) {
        return Result<CanMessage>::failure(ProtocolError::InvalidEnumValue);
    }

    if (frame.length == TrainFunctionQueryLength) {
        return Result<CanMessage>::success(
            CanMessage{id, TrainFunction{locomotiveUid.value(), functionNumber.value(), {}}});
    }

    const auto value = reader.readU8();
    if (!value) {
        return Result<CanMessage>::failure(ProtocolError::BufferTooShort);
    }
    if (value.value() > 31) {
        return Result<CanMessage>::failure(ProtocolError::InvalidEnumValue);
    }

    return Result<CanMessage>::success(CanMessage{
        id, TrainFunction{locomotiveUid.value(), functionNumber.value(), value.value()}});
}

Result<CanMessage> decodeSystemCommand(const CanId &id, const CanFrame &frame) {
    const auto subcommand = frame.length > 4 ? frame.data[4] : static_cast<std::uint8_t>(0xFF);
    const auto expectedLength = [&]() {
        switch (static_cast<SystemSubcommand>(subcommand)) {
        case SystemSubcommand::TrainDataProtocol:
        case SystemSubcommand::TrackProtocolActivate:
            return SystemTrainDataProtocolLength;
        case SystemSubcommand::SwitchingTime:
            return SystemSwitchingTimeLength;
        case SystemSubcommand::MfxNew:
            return SystemMfxNewRegistrationCounterLength;
        case SystemSubcommand::Overthrottle:
            return SystemOverloadLength;
        case SystemSubcommand::Status:
            return frame.length == SystemStatusResponseLength ? SystemStatusResponseLength
                                                              : SystemStatusQueryLength;
        default:
            return SystemCommandLength;
        }
    }();
    if (frame.length != expectedLength) {
        return Result<CanMessage>::failure(ProtocolError::InvalidDataLength);
    }

    ::can_rail::protocol::ByteReader reader(frame.data.data(), frame.length);
    const auto deviceUid = reader.readU32BigEndian();
    const auto subcommandValue = reader.readU8();
    if (!deviceUid || !subcommandValue) {
        return Result<CanMessage>::failure(ProtocolError::BufferTooShort);
    }

    switch (static_cast<SystemSubcommand>(subcommandValue.value())) {
    case SystemSubcommand::Stop:
        return Result<CanMessage>::success(CanMessage{id, SystemStop{deviceUid.value()}});
    case SystemSubcommand::Go:
        return Result<CanMessage>::success(CanMessage{id, SystemGo{deviceUid.value()}});
    case SystemSubcommand::Halt:
        return Result<CanMessage>::success(CanMessage{id, SystemHalt{deviceUid.value()}});
    case SystemSubcommand::TrainEmergencyHalt:
        return Result<CanMessage>::success(
            CanMessage{id, SystemTrainEmergencyHalt{deviceUid.value()}});
    case SystemSubcommand::TrainCycleStop:
        return Result<CanMessage>::success(CanMessage{id, SystemTrainCycleStop{deviceUid.value()}});
    case SystemSubcommand::TrainDataProtocol: {
        const auto protocol = reader.readU8();
        if (!protocol) {
            return Result<CanMessage>::failure(ProtocolError::BufferTooShort);
        }
        return Result<CanMessage>::success(
            CanMessage{id, SystemTrainDataProtocol{deviceUid.value(), protocol.value()}});
    }
    case SystemSubcommand::SwitchingTime: {
        const auto time = reader.readU16BigEndian();
        if (!time) {
            return Result<CanMessage>::failure(ProtocolError::BufferTooShort);
        }
        return Result<CanMessage>::success(
            CanMessage{id, SystemSwitchingTime{deviceUid.value(), time.value()}});
    }
    case SystemSubcommand::TrackProtocolActivate: {
        const auto protocolMask = reader.readU8();
        if (!protocolMask) {
            return Result<CanMessage>::failure(ProtocolError::BufferTooShort);
        }
        return Result<CanMessage>::success(
            CanMessage{id, SystemTrackProtocolActivate{deviceUid.value(), protocolMask.value()}});
    }
    case SystemSubcommand::MfxNew: {
        const auto counter = reader.readU16BigEndian();
        if (!counter) {
            return Result<CanMessage>::failure(ProtocolError::BufferTooShort);
        }
        return Result<CanMessage>::success(
            CanMessage{id, SystemMfxNewRegistrationCounter{deviceUid.value(), counter.value()}});
    }
    case SystemSubcommand::Overthrottle: {
        const auto channel = reader.readU8();
        if (!channel) {
            return Result<CanMessage>::failure(ProtocolError::BufferTooShort);
        }
        return Result<CanMessage>::success(
            CanMessage{id, SystemOverload{deviceUid.value(), channel.value()}});
    }
    case SystemSubcommand::Status: {
        const auto channel = reader.readU8();
        if (!channel) {
            return Result<CanMessage>::failure(ProtocolError::BufferTooShort);
        }
        if (frame.length == SystemStatusQueryLength) {
            return Result<CanMessage>::success(
                CanMessage{id, SystemStatus{deviceUid.value(), channel.value(), {}}});
        }

        const auto measurement = reader.readU16BigEndian();
        if (!measurement) {
            return Result<CanMessage>::failure(ProtocolError::BufferTooShort);
        }
        return Result<CanMessage>::success(
            CanMessage{id, SystemStatus{deviceUid.value(), channel.value(), measurement.value()}});
    }
    default:
        return Result<CanMessage>::failure(ProtocolError::InvalidEnumValue);
    }
}

} // namespace

Result<CanMessage> CanCodec::decode(const CanFrame &frame) {
    if (frame.length > CanFrame::MaxDataLength) {
        return Result<CanMessage>::failure(ProtocolError::InvalidDataLength);
    }

    const auto id = CanId::decode(frame.identifier);
    if (!id) {
        return Result<CanMessage>::failure(id.error());
    }

    if (id.value().command == CanCommand::TrainSpeed) {
        return decodeTrainSpeed(id.value(), frame);
    }
    if (id.value().command == CanCommand::TrainDirection) {
        return decodeTrainDirection(id.value(), frame);
    }
    if (id.value().command == CanCommand::TrainFunction) {
        return decodeTrainFunction(id.value(), frame);
    }
    if (id.value().command == CanCommand::System) {
        return decodeSystemCommand(id.value(), frame);
    }
    if (id.value().command == CanCommand::UserPing) {
        if (frame.length != 5 && frame.length != 8) {
            return Result<CanMessage>::failure(ProtocolError::InvalidDataLength);
        }

        ::can_rail::protocol::ByteReader reader(frame.data.data(), frame.length);
        const auto deviceUid = reader.readU32BigEndian();
        if (!deviceUid) {
            return Result<CanMessage>::failure(ProtocolError::BufferTooShort);
        }

        if (frame.length == 5) {
            return Result<CanMessage>::success(
                CanMessage{id.value(), UserPing{deviceUid.value(), {}, false}});
        }

        std::array<std::uint8_t, 4> versionDb{};
        for (std::size_t i = 0; i < versionDb.size(); ++i) {
            const auto byte = reader.readU8();
            if (!byte) {
                return Result<CanMessage>::failure(ProtocolError::BufferTooShort);
            }
            versionDb[i] = byte.value();
        }

        return Result<CanMessage>::success(
            CanMessage{id.value(), UserPing{deviceUid.value(), versionDb, true}});
    }
    if (id.value().command == CanCommand::StatusDataConfiguration) {
        if (frame.length == StatusDataStreamLength) {
            StatusDataStream stream;
            for (std::size_t i = 0; i < stream.data.size(); ++i) {
                stream.data[i] = frame.data[i];
            }
            return Result<CanMessage>::success(CanMessage{id.value(), stream});
        }
        if (frame.length != StatusDataQueryLength && frame.length != StatusDataResponseLength) {
            return Result<CanMessage>::failure(ProtocolError::InvalidDataLength);
        }

        ::can_rail::protocol::ByteReader reader(frame.data.data(), frame.length);
        const auto deviceUid = reader.readU32BigEndian();
        const auto index = reader.readU8();
        if (!deviceUid || !index) {
            return Result<CanMessage>::failure(ProtocolError::BufferTooShort);
        }
        if (frame.length == StatusDataQueryLength) {
            return Result<CanMessage>::success(
                CanMessage{id.value(), StatusDataQuery{deviceUid.value(), index.value()}});
        }

        const auto packetCount = reader.readU8();
        if (!packetCount) {
            return Result<CanMessage>::failure(ProtocolError::BufferTooShort);
        }
        return Result<CanMessage>::success(CanMessage{
            id.value(), StatusDataResponse{deviceUid.value(), index.value(), packetCount.value()}});
    }
    if (id.value().command == CanCommand::ReadConfig) {
        if (frame.length != ReadConfigMissingValueLength &&
            frame.length != ReadConfigRequestLength) {
            return Result<CanMessage>::failure(ProtocolError::InvalidDataLength);
        }

        ::can_rail::protocol::ByteReader reader(frame.data.data(), frame.length);
        const auto locomotiveUid = reader.readU32BigEndian();
        const auto addressHigh = reader.readU8();
        const auto cvLow = reader.readU8();
        if (!locomotiveUid || !addressHigh || !cvLow) {
            return Result<CanMessage>::failure(ProtocolError::BufferTooShort);
        }

        const auto cvIndex = static_cast<std::uint8_t>(addressHigh.value() >> 2);
        const auto cvNumber =
            static_cast<std::uint16_t>(((addressHigh.value() & 0x03U) << 8) | cvLow.value());
        if (!isValidReadConfigAddress(cvIndex, cvNumber)) {
            return Result<CanMessage>::failure(ProtocolError::InvalidEnumValue);
        }

        if (frame.length == ReadConfigMissingValueLength) {
            return Result<CanMessage>::success(CanMessage{
                id.value(), ReadConfigResponse{locomotiveUid.value(), cvIndex, cvNumber, {}}});
        }

        const auto value = reader.readU8();
        if (!value) {
            return Result<CanMessage>::failure(ProtocolError::BufferTooShort);
        }
        if (id.value().response) {
            return Result<CanMessage>::success(
                CanMessage{id.value(), ReadConfigResponse{locomotiveUid.value(), cvIndex, cvNumber,
                                                          value.value()}});
        }
        return Result<CanMessage>::success(
            CanMessage{id.value(),
                       ReadConfigRequest{locomotiveUid.value(), cvIndex, cvNumber, value.value()}});
    }
    if (id.value().command == CanCommand::WriteConfig) {
        if (frame.length != WriteConfigLength) {
            return Result<CanMessage>::failure(ProtocolError::InvalidDataLength);
        }

        ::can_rail::protocol::ByteReader reader(frame.data.data(), frame.length);
        const auto locomotiveUid = reader.readU32BigEndian();
        const auto addressHigh = reader.readU8();
        const auto cvLow = reader.readU8();
        const auto value = reader.readU8();
        const auto flags = reader.readU8();
        if (!locomotiveUid || !addressHigh || !cvLow || !value || !flags) {
            return Result<CanMessage>::failure(ProtocolError::BufferTooShort);
        }

        const auto cvIndex = static_cast<std::uint8_t>(addressHigh.value() >> 2);
        const auto cvNumber =
            static_cast<std::uint16_t>(((addressHigh.value() & 0x03U) << 8) | cvLow.value());
        if (!isValidReadConfigAddress(cvIndex, cvNumber) ||
            !isValidWriteConfigFlags(flags.value())) {
            return Result<CanMessage>::failure(ProtocolError::InvalidEnumValue);
        }

        if (id.value().response) {
            return Result<CanMessage>::success(
                CanMessage{id.value(), WriteConfigResponse{locomotiveUid.value(), cvIndex, cvNumber,
                                                           value.value(), flags.value()}});
        }
        return Result<CanMessage>::success(
            CanMessage{id.value(), WriteConfigRequest{locomotiveUid.value(), cvIndex, cvNumber,
                                                      value.value(), flags.value()}});
    }
    if (id.value().command == CanCommand::AccessoriesSwitch) {
        if (frame.length != AccessoriesSwitchDefaultLength &&
            frame.length != AccessoriesSwitchTimedLength) {
            return Result<CanMessage>::failure(ProtocolError::InvalidDataLength);
        }

        ::can_rail::protocol::ByteReader reader(frame.data.data(), frame.length);
        const auto accessoryUid = reader.readU32BigEndian();
        const auto position = reader.readU8();
        const auto power = reader.readU8();
        if (!accessoryUid || !position || !power) {
            return Result<CanMessage>::failure(ProtocolError::BufferTooShort);
        }
        if (power.value() > 31) {
            return Result<CanMessage>::failure(ProtocolError::InvalidEnumValue);
        }

        if (frame.length == AccessoriesSwitchDefaultLength) {
            return Result<CanMessage>::success(CanMessage{
                id.value(),
                AccessoriesSwitch{accessoryUid.value(), position.value(), power.value(), {}}});
        }

        const auto switchingTime = reader.readU16BigEndian();
        if (!switchingTime) {
            return Result<CanMessage>::failure(ProtocolError::BufferTooShort);
        }
        return Result<CanMessage>::success(
            CanMessage{id.value(), AccessoriesSwitch{accessoryUid.value(), position.value(),
                                                     power.value(), switchingTime.value()}});
    }
    if (id.value().command == CanCommand::TrainDiscovery) {
        if (id.value().response) {
            if (frame.length != LocDiscoveryAddressLength &&
                frame.length != LocDiscoveryAskRatioLength) {
                return Result<CanMessage>::failure(ProtocolError::InvalidDataLength);
            }

            ::can_rail::protocol::ByteReader reader(frame.data.data(), frame.length);
            const auto mfxUid = reader.readU32BigEndian();
            const auto range = reader.readU8();
            if (!mfxUid || !range) {
                return Result<CanMessage>::failure(ProtocolError::BufferTooShort);
            }
            if (frame.length == LocDiscoveryAddressLength) {
                return Result<CanMessage>::success(CanMessage{
                    id.value(), LocDiscoveryResponse{mfxUid.value(), range.value(), {}}});
            }

            const auto askRatio = reader.readU8();
            if (!askRatio) {
                return Result<CanMessage>::failure(ProtocolError::BufferTooShort);
            }
            return Result<CanMessage>::success(CanMessage{
                id.value(), LocDiscoveryResponse{mfxUid.value(), range.value(), askRatio.value()}});
        }

        if (frame.length != 0 && frame.length != LocDiscoveryProtocolLength &&
            frame.length != LocDiscoveryAddressLength) {
            return Result<CanMessage>::failure(ProtocolError::InvalidDataLength);
        }
        if (frame.length == 0) {
            return Result<CanMessage>::success(CanMessage{id.value(), LocDiscoveryRequest{}});
        }
        if (frame.length == LocDiscoveryProtocolLength) {
            return Result<CanMessage>::success(
                CanMessage{id.value(), LocDiscoveryRequest{frame.data[0], {}, {}}});
        }

        ::can_rail::protocol::ByteReader reader(frame.data.data(), frame.length);
        const auto mfxUid = reader.readU32BigEndian();
        const auto range = reader.readU8();
        if (!mfxUid || !range) {
            return Result<CanMessage>::failure(ProtocolError::BufferTooShort);
        }
        return Result<CanMessage>::success(
            CanMessage{id.value(), LocDiscoveryRequest{{}, mfxUid.value(), range.value()}});
    }
    if (id.value().command == CanCommand::MfxBind) {
        if (frame.length != MfxBindLength) {
            return Result<CanMessage>::failure(ProtocolError::InvalidDataLength);
        }

        ::can_rail::protocol::ByteReader reader(frame.data.data(), frame.length);
        const auto mfxUid = reader.readU32BigEndian();
        const auto mfxSid = reader.readU16BigEndian();
        if (!mfxUid || !mfxSid) {
            return Result<CanMessage>::failure(ProtocolError::BufferTooShort);
        }
        return Result<CanMessage>::success(
            CanMessage{id.value(), MfxBind{mfxUid.value(), mfxSid.value()}});
    }
    if (id.value().command == CanCommand::MfxVerify) {
        if (frame.length != MfxVerifyRequestLength && frame.length != MfxVerifyResponseLength) {
            return Result<CanMessage>::failure(ProtocolError::InvalidDataLength);
        }

        ::can_rail::protocol::ByteReader reader(frame.data.data(), frame.length);
        const auto mfxUid = reader.readU32BigEndian();
        const auto mfxSid = reader.readU16BigEndian();
        if (!mfxUid || !mfxSid) {
            return Result<CanMessage>::failure(ProtocolError::BufferTooShort);
        }
        if (frame.length == MfxVerifyRequestLength) {
            return Result<CanMessage>::success(
                CanMessage{id.value(), MfxVerify{mfxUid.value(), mfxSid.value(), {}}});
        }

        const auto askRatio = reader.readU8();
        if (!askRatio) {
            return Result<CanMessage>::failure(ProtocolError::BufferTooShort);
        }
        return Result<CanMessage>::success(
            CanMessage{id.value(), MfxVerify{mfxUid.value(), mfxSid.value(), askRatio.value()}});
    }

    return Result<CanMessage>::failure(ProtocolError::UnsupportedCommand);
}

Result<CanFrame> CanCodec::encode(const CanMessage &message) {
    const auto encodeSystem = [&message](std::uint32_t uid, SystemSubcommand subcommand) {
        CanFrame frame;
        frame.identifier = message.id.encode();
        frame.length = SystemCommandLength;
        ::can_rail::protocol::ByteWriter writer(frame.data.data(), frame.data.size());
        if (!writer.writeU32BigEndian(uid) ||
            !writer.writeU8(static_cast<std::uint8_t>(subcommand))) {
            return Result<CanFrame>::failure(ProtocolError::BufferFull);
        }
        return Result<CanFrame>::success(frame);
    };

    if (message.id.command == CanCommand::System) {
        if (const auto *stop = std::get_if<SystemStop>(&message.payload)) {
            return encodeSystem(stop->deviceUid, SystemSubcommand::Stop);
        }
        if (const auto *go = std::get_if<SystemGo>(&message.payload)) {
            return encodeSystem(go->deviceUid, SystemSubcommand::Go);
        }
        if (const auto *halt = std::get_if<SystemHalt>(&message.payload)) {
            return encodeSystem(halt->deviceUid, SystemSubcommand::Halt);
        }
        if (const auto *emergencyHalt = std::get_if<SystemTrainEmergencyHalt>(&message.payload)) {
            return encodeSystem(emergencyHalt->locomotiveUid, SystemSubcommand::TrainEmergencyHalt);
        }
        if (const auto *cycleStop = std::get_if<SystemTrainCycleStop>(&message.payload)) {
            return encodeSystem(cycleStop->locomotiveUid, SystemSubcommand::TrainCycleStop);
        }
        if (const auto *trainData = std::get_if<SystemTrainDataProtocol>(&message.payload)) {
            CanFrame frame;
            frame.identifier = message.id.encode();
            frame.length = SystemTrainDataProtocolLength;
            ::can_rail::protocol::ByteWriter writer(frame.data.data(), frame.data.size());
            if (!writer.writeU32BigEndian(trainData->locomotiveUid) ||
                !writer.writeU8(static_cast<std::uint8_t>(SystemSubcommand::TrainDataProtocol)) ||
                !writer.writeU8(trainData->protocol)) {
                return Result<CanFrame>::failure(ProtocolError::BufferFull);
            }
            return Result<CanFrame>::success(frame);
        }
        if (const auto *switchingTime = std::get_if<SystemSwitchingTime>(&message.payload)) {
            CanFrame frame;
            frame.identifier = message.id.encode();
            frame.length = SystemSwitchingTimeLength;
            ::can_rail::protocol::ByteWriter writer(frame.data.data(), frame.data.size());
            if (!writer.writeU32BigEndian(switchingTime->deviceUid) ||
                !writer.writeU8(static_cast<std::uint8_t>(SystemSubcommand::SwitchingTime)) ||
                !writer.writeU16BigEndian(switchingTime->time)) {
                return Result<CanFrame>::failure(ProtocolError::BufferFull);
            }
            return Result<CanFrame>::success(frame);
        }
        if (const auto *activate = std::get_if<SystemTrackProtocolActivate>(&message.payload)) {
            CanFrame frame;
            frame.identifier = message.id.encode();
            frame.length = SystemTrackProtocolActivateLength;
            ::can_rail::protocol::ByteWriter writer(frame.data.data(), frame.data.size());
            if (!writer.writeU32BigEndian(activate->deviceUid) ||
                !writer.writeU8(
                    static_cast<std::uint8_t>(SystemSubcommand::TrackProtocolActivate)) ||
                !writer.writeU8(activate->protocolMask)) {
                return Result<CanFrame>::failure(ProtocolError::BufferFull);
            }
            return Result<CanFrame>::success(frame);
        }
        if (const auto *counter = std::get_if<SystemMfxNewRegistrationCounter>(&message.payload)) {
            CanFrame frame;
            frame.identifier = message.id.encode();
            frame.length = SystemMfxNewRegistrationCounterLength;
            ::can_rail::protocol::ByteWriter writer(frame.data.data(), frame.data.size());
            if (!writer.writeU32BigEndian(counter->deviceUid) ||
                !writer.writeU8(static_cast<std::uint8_t>(SystemSubcommand::MfxNew)) ||
                !writer.writeU16BigEndian(counter->counter)) {
                return Result<CanFrame>::failure(ProtocolError::BufferFull);
            }
            return Result<CanFrame>::success(frame);
        }
        if (const auto *overload = std::get_if<SystemOverload>(&message.payload)) {
            CanFrame frame;
            frame.identifier = message.id.encode();
            frame.length = SystemOverloadLength;
            ::can_rail::protocol::ByteWriter writer(frame.data.data(), frame.data.size());
            if (!writer.writeU32BigEndian(overload->deviceUid) ||
                !writer.writeU8(static_cast<std::uint8_t>(SystemSubcommand::Overthrottle)) ||
                !writer.writeU8(overload->channel)) {
                return Result<CanFrame>::failure(ProtocolError::BufferFull);
            }
            return Result<CanFrame>::success(frame);
        }
        if (const auto *status = std::get_if<SystemStatus>(&message.payload)) {
            CanFrame frame;
            frame.identifier = message.id.encode();
            frame.length = status->measurement.has_value() ? SystemStatusResponseLength
                                                           : SystemStatusQueryLength;
            ::can_rail::protocol::ByteWriter writer(frame.data.data(), frame.data.size());
            if (!writer.writeU32BigEndian(status->deviceUid) ||
                !writer.writeU8(static_cast<std::uint8_t>(SystemSubcommand::Status)) ||
                !writer.writeU8(status->channel)) {
                return Result<CanFrame>::failure(ProtocolError::BufferFull);
            }
            if (status->measurement.has_value() &&
                !writer.writeU16BigEndian(*status->measurement)) {
                return Result<CanFrame>::failure(ProtocolError::BufferFull);
            }
            return Result<CanFrame>::success(frame);
        }
        return Result<CanFrame>::failure(ProtocolError::UnsupportedCommand);
    }

    if (message.id.command == CanCommand::UserPing) {
        const auto *ping = std::get_if<UserPing>(&message.payload);
        if (ping == nullptr) {
            return Result<CanFrame>::failure(ProtocolError::UnsupportedCommand);
        }

        CanFrame frame;
        frame.identifier = message.id.encode();
        frame.length = ping->hasVersionDb ? 8 : 5;
        ::can_rail::protocol::ByteWriter writer(frame.data.data(), frame.data.size());
        if (!writer.writeU32BigEndian(ping->deviceUid.value_or(0))) {
            return Result<CanFrame>::failure(ProtocolError::BufferFull);
        }
        if (ping->hasVersionDb) {
            for (const auto byte : ping->versionDb) {
                if (!writer.writeU8(byte)) {
                    return Result<CanFrame>::failure(ProtocolError::BufferFull);
                }
            }
        }
        return Result<CanFrame>::success(frame);
    }

    if (message.id.command == CanCommand::StatusDataConfiguration) {
        CanFrame frame;
        frame.identifier = message.id.encode();
        ::can_rail::protocol::ByteWriter writer(frame.data.data(), frame.data.size());

        if (const auto *query = std::get_if<StatusDataQuery>(&message.payload)) {
            frame.length = StatusDataQueryLength;
            if (!writer.writeU32BigEndian(query->deviceUid) || !writer.writeU8(query->index)) {
                return Result<CanFrame>::failure(ProtocolError::BufferFull);
            }
            return Result<CanFrame>::success(frame);
        }
        if (const auto *stream = std::get_if<StatusDataStream>(&message.payload)) {
            frame.length = StatusDataStreamLength;
            for (const auto byte : stream->data) {
                if (!writer.writeU8(byte)) {
                    return Result<CanFrame>::failure(ProtocolError::BufferFull);
                }
            }
            return Result<CanFrame>::success(frame);
        }
        if (const auto *response = std::get_if<StatusDataResponse>(&message.payload)) {
            frame.length = StatusDataResponseLength;
            if (!writer.writeU32BigEndian(response->deviceUid) ||
                !writer.writeU8(response->index) || !writer.writeU8(response->packetCount)) {
                return Result<CanFrame>::failure(ProtocolError::BufferFull);
            }
            return Result<CanFrame>::success(frame);
        }
        return Result<CanFrame>::failure(ProtocolError::UnsupportedCommand);
    }

    if (message.id.command == CanCommand::ReadConfig) {
        CanFrame frame;
        frame.identifier = message.id.encode();
        ::can_rail::protocol::ByteWriter writer(frame.data.data(), frame.data.size());

        if (const auto *request = std::get_if<ReadConfigRequest>(&message.payload)) {
            if (!isValidReadConfigAddress(request->cvIndex, request->cvNumber) ||
                request->count > 63) {
                return Result<CanFrame>::failure(ProtocolError::InvalidEnumValue);
            }
            frame.length = ReadConfigRequestLength;
            if (!writer.writeU32BigEndian(request->locomotiveUid) ||
                !writer.writeU8(encodeReadConfigAddress(request->cvIndex, request->cvNumber)) ||
                !writer.writeU8(static_cast<std::uint8_t>(request->cvNumber & 0xFF)) ||
                !writer.writeU8(request->count)) {
                return Result<CanFrame>::failure(ProtocolError::BufferFull);
            }
            return Result<CanFrame>::success(frame);
        }
        if (const auto *response = std::get_if<ReadConfigResponse>(&message.payload)) {
            if (!isValidReadConfigAddress(response->cvIndex, response->cvNumber)) {
                return Result<CanFrame>::failure(ProtocolError::InvalidEnumValue);
            }
            frame.length = response->value.has_value() ? ReadConfigResponseLength
                                                       : ReadConfigMissingValueLength;
            if (!writer.writeU32BigEndian(response->locomotiveUid) ||
                !writer.writeU8(encodeReadConfigAddress(response->cvIndex, response->cvNumber)) ||
                !writer.writeU8(static_cast<std::uint8_t>(response->cvNumber & 0xFF))) {
                return Result<CanFrame>::failure(ProtocolError::BufferFull);
            }
            if (response->value.has_value() && !writer.writeU8(*response->value)) {
                return Result<CanFrame>::failure(ProtocolError::BufferFull);
            }
            return Result<CanFrame>::success(frame);
        }
        return Result<CanFrame>::failure(ProtocolError::UnsupportedCommand);
    }

    if (message.id.command == CanCommand::WriteConfig) {
        CanFrame frame;
        frame.identifier = message.id.encode();
        frame.length = WriteConfigLength;
        ::can_rail::protocol::ByteWriter writer(frame.data.data(), frame.data.size());

        const auto writeCommon = [&writer](std::uint32_t locomotiveUid, std::uint8_t cvIndex,
                                           std::uint16_t cvNumber, std::uint8_t value,
                                           std::uint8_t flags) {
            return writer.writeU32BigEndian(locomotiveUid) &&
                   writer.writeU8(encodeReadConfigAddress(cvIndex, cvNumber)) &&
                   writer.writeU8(static_cast<std::uint8_t>(cvNumber & 0xFF)) &&
                   writer.writeU8(value) && writer.writeU8(flags);
        };

        if (const auto *request = std::get_if<WriteConfigRequest>(&message.payload)) {
            if (!isValidReadConfigAddress(request->cvIndex, request->cvNumber) ||
                !isValidWriteConfigFlags(request->control)) {
                return Result<CanFrame>::failure(ProtocolError::InvalidEnumValue);
            }
            if (!writeCommon(request->locomotiveUid, request->cvIndex, request->cvNumber,
                             request->value, request->control)) {
                return Result<CanFrame>::failure(ProtocolError::BufferFull);
            }
            return Result<CanFrame>::success(frame);
        }
        if (const auto *response = std::get_if<WriteConfigResponse>(&message.payload)) {
            if (!isValidReadConfigAddress(response->cvIndex, response->cvNumber) ||
                !isValidWriteConfigFlags(response->result)) {
                return Result<CanFrame>::failure(ProtocolError::InvalidEnumValue);
            }
            if (!writeCommon(response->locomotiveUid, response->cvIndex, response->cvNumber,
                             response->value, response->result)) {
                return Result<CanFrame>::failure(ProtocolError::BufferFull);
            }
            return Result<CanFrame>::success(frame);
        }
        return Result<CanFrame>::failure(ProtocolError::UnsupportedCommand);
    }

    if (message.id.command == CanCommand::AccessoriesSwitch) {
        const auto *accessory = std::get_if<AccessoriesSwitch>(&message.payload);
        if (accessory == nullptr || accessory->power > 31) {
            return Result<CanFrame>::failure(ProtocolError::InvalidEnumValue);
        }

        CanFrame frame;
        frame.identifier = message.id.encode();
        frame.length = accessory->switchingTime.has_value() ? AccessoriesSwitchTimedLength
                                                            : AccessoriesSwitchDefaultLength;
        ::can_rail::protocol::ByteWriter writer(frame.data.data(), frame.data.size());
        if (!writer.writeU32BigEndian(accessory->accessoryUid) ||
            !writer.writeU8(accessory->position) || !writer.writeU8(accessory->power)) {
            return Result<CanFrame>::failure(ProtocolError::BufferFull);
        }
        if (accessory->switchingTime.has_value() &&
            !writer.writeU16BigEndian(*accessory->switchingTime)) {
            return Result<CanFrame>::failure(ProtocolError::BufferFull);
        }
        return Result<CanFrame>::success(frame);
    }

    if (message.id.command == CanCommand::TrainDiscovery) {
        if (const auto *request = std::get_if<LocDiscoveryRequest>(&message.payload)) {
            if (message.id.response ||
                (request->protocol.has_value() &&
                 (request->mfxUid.has_value() || request->range.has_value())) ||
                (request->mfxUid.has_value() != request->range.has_value())) {
                return Result<CanFrame>::failure(ProtocolError::InvalidEnumValue);
            }

            CanFrame frame;
            frame.identifier = message.id.encode();
            ::can_rail::protocol::ByteWriter writer(frame.data.data(), frame.data.size());
            if (request->protocol.has_value()) {
                frame.length = LocDiscoveryProtocolLength;
                if (!writer.writeU8(*request->protocol)) {
                    return Result<CanFrame>::failure(ProtocolError::BufferFull);
                }
            } else if (request->mfxUid.has_value()) {
                frame.length = LocDiscoveryAddressLength;
                if (!writer.writeU32BigEndian(*request->mfxUid) ||
                    !writer.writeU8(*request->range)) {
                    return Result<CanFrame>::failure(ProtocolError::BufferFull);
                }
            } else {
                frame.length = 0;
            }
            return Result<CanFrame>::success(frame);
        }

        if (const auto *response = std::get_if<LocDiscoveryResponse>(&message.payload)) {
            if (!message.id.response) {
                return Result<CanFrame>::failure(ProtocolError::InvalidEnumValue);
            }
            CanFrame frame;
            frame.identifier = message.id.encode();
            frame.length = response->askRatio.has_value() ? LocDiscoveryAskRatioLength
                                                          : LocDiscoveryAddressLength;
            ::can_rail::protocol::ByteWriter writer(frame.data.data(), frame.data.size());
            if (!writer.writeU32BigEndian(response->mfxUid) || !writer.writeU8(response->range)) {
                return Result<CanFrame>::failure(ProtocolError::BufferFull);
            }
            if (response->askRatio.has_value() && !writer.writeU8(*response->askRatio)) {
                return Result<CanFrame>::failure(ProtocolError::BufferFull);
            }
            return Result<CanFrame>::success(frame);
        }
        return Result<CanFrame>::failure(ProtocolError::UnsupportedCommand);
    }

    if (message.id.command == CanCommand::MfxBind) {
        const auto *bind = std::get_if<MfxBind>(&message.payload);
        if (bind == nullptr) {
            return Result<CanFrame>::failure(ProtocolError::UnsupportedCommand);
        }

        CanFrame frame;
        frame.identifier = message.id.encode();
        frame.length = MfxBindLength;
        ::can_rail::protocol::ByteWriter writer(frame.data.data(), frame.data.size());
        if (!writer.writeU32BigEndian(bind->mfxUid) || !writer.writeU16BigEndian(bind->mfxSid)) {
            return Result<CanFrame>::failure(ProtocolError::BufferFull);
        }
        return Result<CanFrame>::success(frame);
    }

    if (message.id.command == CanCommand::MfxVerify) {
        const auto *verify = std::get_if<MfxVerify>(&message.payload);
        if (verify == nullptr) {
            return Result<CanFrame>::failure(ProtocolError::UnsupportedCommand);
        }
        if (verify->askRatio.has_value() && !message.id.response) {
            return Result<CanFrame>::failure(ProtocolError::InvalidEnumValue);
        }

        CanFrame frame;
        frame.identifier = message.id.encode();
        frame.length =
            verify->askRatio.has_value() ? MfxVerifyResponseLength : MfxVerifyRequestLength;
        ::can_rail::protocol::ByteWriter writer(frame.data.data(), frame.data.size());
        if (!writer.writeU32BigEndian(verify->mfxUid) ||
            !writer.writeU16BigEndian(verify->mfxSid)) {
            return Result<CanFrame>::failure(ProtocolError::BufferFull);
        }
        if (verify->askRatio.has_value() && !writer.writeU8(*verify->askRatio)) {
            return Result<CanFrame>::failure(ProtocolError::BufferFull);
        }
        return Result<CanFrame>::success(frame);
    }

    const auto *trainSpeed = std::get_if<TrainSpeed>(&message.payload);
    if (trainSpeed == nullptr || message.id.command != CanCommand::TrainSpeed) {
        const auto *trainDirection = std::get_if<TrainDirection>(&message.payload);
        if (trainDirection != nullptr && message.id.command == CanCommand::TrainDirection) {
            if (!trainDirection->direction.has_value()) {
                CanFrame frame;
                frame.identifier = message.id.encode();
                frame.length = TrainDirectionQueryLength;
                ::can_rail::protocol::ByteWriter writer(frame.data.data(), frame.data.size());
                if (!writer.writeU32BigEndian(trainDirection->locomotiveUid)) {
                    return Result<CanFrame>::failure(ProtocolError::BufferFull);
                }
                return Result<CanFrame>::success(frame);
            }

            const auto direction = static_cast<std::uint8_t>(*trainDirection->direction);
            if (direction > static_cast<std::uint8_t>(Direction::Change)) {
                return Result<CanFrame>::failure(ProtocolError::InvalidEnumValue);
            }

            CanFrame frame;
            frame.identifier = message.id.encode();
            frame.length = TrainDirectionLength;
            ::can_rail::protocol::ByteWriter writer(frame.data.data(), frame.data.size());
            if (!writer.writeU32BigEndian(trainDirection->locomotiveUid) ||
                !writer.writeU8(direction)) {
                return Result<CanFrame>::failure(ProtocolError::BufferFull);
            }
            return Result<CanFrame>::success(frame);
        }

        const auto *trainFunction = std::get_if<TrainFunction>(&message.payload);
        if (trainFunction != nullptr && message.id.command == CanCommand::TrainFunction) {
            if (trainFunction->functionNumber > 31) {
                return Result<CanFrame>::failure(ProtocolError::InvalidEnumValue);
            }
            if (trainFunction->value.has_value() && *trainFunction->value > 31) {
                return Result<CanFrame>::failure(ProtocolError::InvalidEnumValue);
            }

            CanFrame frame;
            frame.identifier = message.id.encode();
            frame.length =
                trainFunction->value.has_value() ? TrainFunctionLength : TrainFunctionQueryLength;
            ::can_rail::protocol::ByteWriter writer(frame.data.data(), frame.data.size());
            if (!writer.writeU32BigEndian(trainFunction->locomotiveUid) ||
                !writer.writeU8(trainFunction->functionNumber)) {
                return Result<CanFrame>::failure(ProtocolError::BufferFull);
            }
            if (trainFunction->value.has_value() && !writer.writeU8(*trainFunction->value)) {
                return Result<CanFrame>::failure(ProtocolError::BufferFull);
            }
            return Result<CanFrame>::success(frame);
        }

        return Result<CanFrame>::failure(ProtocolError::UnsupportedCommand);
    }

    CanFrame frame;
    frame.identifier = message.id.encode();
    frame.length = trainSpeed->speed.has_value() ? TrainSpeedLength : TrainSpeedQueryLength;

    ::can_rail::protocol::ByteWriter writer(frame.data.data(), frame.data.size());
    if (!writer.writeU32BigEndian(trainSpeed->locomotiveUid)) {
        return Result<CanFrame>::failure(ProtocolError::BufferFull);
    }
    if (trainSpeed->speed.has_value() && !writer.writeU16BigEndian(*trainSpeed->speed)) {
        return Result<CanFrame>::failure(ProtocolError::BufferFull);
    }

    return Result<CanFrame>::success(frame);
}

} // namespace can_rail::protocol::can
