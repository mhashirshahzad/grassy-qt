#include "playerdata.hpp"

#include <QFile>
#include <QHash>
#include <QVector>

#include <array>
// TODO: add ender chest... hunger and other stuff's support
namespace
{
constexpr qsizetype MaxCompressedSize = 32 * 1024 * 1024;
constexpr qsizetype MaxDecompressedSize = 64 * 1024 * 1024;
constexpr qint32 MaxCollectionSize = 100000;
constexpr int MaxNestingDepth = 64;

class DeflateReader
{
  public:
    DeflateReader(const QByteArray &data, qsizetype offset, qsizetype limit)
        : m_data(data), m_offset(offset), m_limit(limit)
    {
    }

    bool readBits(int count, quint32 &value)
    {
        value = 0;
        if (count < 0 || count > 24)
            return false;
        for (int bit = 0; bit < count; ++bit)
        {
            if (m_offset >= m_limit)
                return false;
            const quint8 byte = static_cast<quint8>(m_data.at(m_offset));
            value |= static_cast<quint32>((byte >> m_bitOffset) & 1) << bit;
            if (++m_bitOffset == 8)
            {
                m_bitOffset = 0;
                ++m_offset;
            }
        }
        return true;
    }

    bool alignToByte()
    {
        if (m_bitOffset != 0)
        {
            m_bitOffset = 0;
            ++m_offset;
        }
        return m_offset <= m_limit;
    }

    bool readAlignedBytes(qsizetype count, QByteArray &output)
    {
        if (m_bitOffset != 0 || count < 0 || count > m_limit - m_offset ||
            output.size() + count > MaxDecompressedSize)
            return false;
        output.append(m_data.constData() + m_offset, count);
        m_offset += count;
        return true;
    }

    qsizetype byteOffset() const { return m_offset; }

  private:
    const QByteArray &m_data;
    qsizetype m_offset;
    qsizetype m_limit;
    int m_bitOffset = 0;
};

class HuffmanTable
{
  public:
    bool build(const QVector<quint8> &lengths, bool allowEmpty = false)
    {
        std::array<quint16, 16> counts{};
        std::array<quint16, 16> nextCode{};
        m_codes.clear();
        m_maxLength = 0;

        for (quint8 length : lengths)
        {
            if (length > 15)
                return false;
            if (length > 0)
            {
                ++counts[length];
                m_maxLength = qMax(m_maxLength, static_cast<int>(length));
            }
        }
        if (m_maxLength == 0)
            return allowEmpty;

        quint32 code = 0;
        for (int bits = 1; bits <= 15; ++bits)
        {
            code = (code + counts[bits - 1]) << 1;
            if (code + counts[bits] > (1u << bits))
                return false;
            nextCode[bits] = static_cast<quint16>(code);
        }

        for (qsizetype symbol = 0; symbol < lengths.size(); ++symbol)
        {
            const quint8 length = lengths.at(symbol);
            if (length == 0)
                continue;
            const quint32 key = (static_cast<quint32>(length) << 16) | nextCode[length]++;
            m_codes.insert(key, static_cast<quint16>(symbol));
        }
        return true;
    }

    bool decode(DeflateReader &reader, quint16 &symbol) const
    {
        quint32 code = 0;
        for (int length = 1; length <= m_maxLength; ++length)
        {
            quint32 bit = 0;
            if (!reader.readBits(1, bit))
                return false;
            code = (code << 1) | bit;
            const auto found = m_codes.constFind((static_cast<quint32>(length) << 16) | code);
            if (found != m_codes.cend())
            {
                symbol = found.value();
                return true;
            }
        }
        return false;
    }

  private:
    QHash<quint32, quint16> m_codes;
    int m_maxLength = 0;
};

bool readDeflateSymbol(DeflateReader &reader, const HuffmanTable &table, quint16 &symbol)
{
    return table.decode(reader, symbol);
}

bool inflateCompressedBlock(DeflateReader &reader, const HuffmanTable &literalLengths,
                            const HuffmanTable &distances, QByteArray &output)
{
    static constexpr std::array<quint16, 29> lengthBase{3,  4,  5,  6,   7,   8,   9,   10,  11, 13,
                                                        15, 17, 19, 23,  27,  31,  35,  43,  51, 59,
                                                        67, 83, 99, 115, 131, 163, 195, 227, 258};
    static constexpr std::array<quint8, 29> lengthExtra{0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                                        2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static constexpr std::array<quint16, 30> distanceBase{
        1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
        193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static constexpr std::array<quint8, 30> distanceExtra{0, 0, 0,  0,  1,  1,  2,  2,  3,  3,
                                                          4, 4, 5,  5,  6,  6,  7,  7,  8,  8,
                                                          9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

    while (true)
    {
        quint16 symbol = 0;
        if (!readDeflateSymbol(reader, literalLengths, symbol))
            return false;
        if (symbol < 256)
        {
            output.append(static_cast<char>(symbol));
            if (output.size() > MaxDecompressedSize)
                return false;
            continue;
        }
        if (symbol == 256)
            return true;
        if (symbol < 257 || symbol > 285)
            return false;

        const qsizetype lengthIndex = symbol - 257;
        quint32 extraLength = 0;
        if (!reader.readBits(lengthExtra[lengthIndex], extraLength))
            return false;
        const qsizetype length = lengthBase[lengthIndex] + extraLength;

        quint16 distanceSymbol = 0;
        if (!readDeflateSymbol(reader, distances, distanceSymbol) || distanceSymbol >= 30)
            return false;
        quint32 extraDistance = 0;
        if (!reader.readBits(distanceExtra[distanceSymbol], extraDistance))
            return false;
        const qsizetype distance = distanceBase[distanceSymbol] + extraDistance;
        if (distance <= 0 || distance > output.size() ||
            output.size() + length > MaxDecompressedSize)
            return false;

        for (qsizetype index = 0; index < length; ++index)
            output.append(output.at(output.size() - distance));
    }
}

bool buildDynamicTables(DeflateReader &reader, HuffmanTable &literalLengths,
                        HuffmanTable &distances)
{
    static constexpr std::array<quint8, 19> codeLengthOrder{16, 17, 18, 0, 8,  7, 9,  6, 10, 5,
                                                            11, 4,  12, 3, 13, 2, 14, 1, 15};

    quint32 value = 0;
    if (!reader.readBits(5, value))
        return false;
    const int literalCount = static_cast<int>(value) + 257;
    if (!reader.readBits(5, value))
        return false;
    const int distanceCount = static_cast<int>(value) + 1;
    if (!reader.readBits(4, value))
        return false;
    const int codeLengthCount = static_cast<int>(value) + 4;

    QVector<quint8> codeLengths(19, 0);
    for (int index = 0; index < codeLengthCount; ++index)
    {
        if (!reader.readBits(3, value))
            return false;
        codeLengths[codeLengthOrder[index]] = static_cast<quint8>(value);
    }

    HuffmanTable codeLengthTable;
    if (!codeLengthTable.build(codeLengths))
        return false;

    QVector<quint8> lengths;
    lengths.reserve(literalCount + distanceCount);
    while (lengths.size() < literalCount + distanceCount)
    {
        quint16 symbol = 0;
        if (!codeLengthTable.decode(reader, symbol))
            return false;
        if (symbol <= 15)
        {
            lengths.append(static_cast<quint8>(symbol));
            continue;
        }

        int repeatCount = 0;
        quint8 repeatedLength = 0;
        if (symbol == 16)
        {
            if (lengths.isEmpty() || !reader.readBits(2, value))
                return false;
            repeatCount = static_cast<int>(value) + 3;
            repeatedLength = lengths.constLast();
        }
        else if (symbol == 17)
        {
            if (!reader.readBits(3, value))
                return false;
            repeatCount = static_cast<int>(value) + 3;
        }
        else if (symbol == 18)
        {
            if (!reader.readBits(7, value))
                return false;
            repeatCount = static_cast<int>(value) + 11;
        }
        else
        {
            return false;
        }

        if (lengths.size() + repeatCount > literalCount + distanceCount)
            return false;
        for (int index = 0; index < repeatCount; ++index)
            lengths.append(repeatedLength);
    }

    QVector<quint8> literalLengthsList = lengths.mid(0, literalCount);
    QVector<quint8> distanceLengthsList = lengths.mid(literalCount, distanceCount);
    return literalLengthsList.at(256) != 0 && literalLengths.build(literalLengthsList) &&
           distances.build(distanceLengthsList, true);
}

bool inflateDeflate(DeflateReader &reader, QByteArray &output)
{
    static constexpr std::array<quint8, 32> distanceCodes{5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5,
                                                          5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5,
                                                          5, 5, 5, 5, 5, 5, 5, 5, 5, 5};

    bool finalBlock = false;
    while (!finalBlock)
    {
        quint32 value = 0;
        if (!reader.readBits(1, value))
            return false;
        finalBlock = value != 0;
        if (!reader.readBits(2, value))
            return false;

        if (value == 0)
        {
            if (!reader.alignToByte())
                return false;
            quint32 length = 0;
            quint32 inverseLength = 0;
            if (!reader.readBits(16, length) || !reader.readBits(16, inverseLength) ||
                (length ^ 0xffffu) != inverseLength ||
                !reader.readAlignedBytes(static_cast<qsizetype>(length), output))
                return false;
            continue;
        }
        if (value == 3)
            return false;

        HuffmanTable literalLengths;
        HuffmanTable distances;
        if (value == 1)
        {
            QVector<quint8> literalLengthVector(288, 8);
            for (int symbol = 144; symbol <= 255; ++symbol)
                literalLengthVector[symbol] = 9;
            for (int symbol = 256; symbol <= 279; ++symbol)
                literalLengthVector[symbol] = 7;
            QVector<quint8> distanceLengthVector(distanceCodes.begin(), distanceCodes.end());
            if (!literalLengths.build(literalLengthVector) ||
                !distances.build(distanceLengthVector))
                return false;
        }
        else if (!buildDynamicTables(reader, literalLengths, distances))
        {
            return false;
        }

        if (!inflateCompressedBlock(reader, literalLengths, distances, output))
            return false;
    }

    return reader.alignToByte();
}

bool readLittleEndian(const QByteArray &data, qsizetype &offset, int byteCount, quint32 &value)
{
    if (byteCount < 1 || byteCount > 4 || offset < 0 || offset + byteCount > data.size())
        return false;
    value = 0;
    for (int index = 0; index < byteCount; ++index)
    {
        value |= static_cast<quint32>(static_cast<quint8>(data.at(offset++))) << (index * 8);
    }
    return true;
}

bool skipZeroTerminated(const QByteArray &data, qsizetype &offset, qsizetype limit)
{
    const qsizetype start = offset;
    while (offset < limit && data.at(offset++) != '\0')
    {
    }
    return offset > start && data.at(offset - 1) == '\0';
}

quint32 crc32(const QByteArray &data)
{
    quint32 crc = 0xffffffffu;
    for (char character : data)
    {
        crc ^= static_cast<quint8>(character);
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0u);
    }
    return ~crc;
}

QByteArray decompressNbt(const QByteArray &input)
{
    if (input.size() < 18 || input.size() > MaxCompressedSize ||
        static_cast<quint8>(input.at(0)) != 0x1f || static_cast<quint8>(input.at(1)) != 0x8b ||
        static_cast<quint8>(input.at(2)) != 8)
        return {};

    const quint8 flags = static_cast<quint8>(input.at(3));
    if ((flags & 0xe0) != 0)
        return {};

    qsizetype offset = 10;
    const qsizetype trailerOffset = input.size() - 8;
    quint32 extraLength = 0;
    if ((flags & 0x04) != 0)
    {
        if (!readLittleEndian(input, offset, 2, extraLength) ||
            offset + extraLength > trailerOffset)
            return {};
        offset += extraLength;
    }
    if ((flags & 0x08) != 0 && !skipZeroTerminated(input, offset, trailerOffset))
        return {};
    if ((flags & 0x10) != 0 && !skipZeroTerminated(input, offset, trailerOffset))
        return {};
    if ((flags & 0x02) != 0)
    {
        if (offset + 2 > trailerOffset)
            return {};
        offset += 2;
    }

    DeflateReader reader(input, offset, trailerOffset);
    QByteArray output;
    if (!inflateDeflate(reader, output) || reader.byteOffset() != trailerOffset)
        return {};

    quint32 expectedCrc = 0;
    quint32 expectedSize = 0;
    offset = trailerOffset;
    if (!readLittleEndian(input, offset, 4, expectedCrc) ||
        !readLittleEndian(input, offset, 4, expectedSize) || expectedCrc != crc32(output) ||
        expectedSize != static_cast<quint32>(output.size()))
        return {};
    return output;
}

class NbtReader
{
  public:
    explicit NbtReader(const QByteArray &data) : m_data(data) {}

    bool readInventory(QVariantList &inventory)
    {
        quint8 rootType = 0;
        QString rootName;
        if (!readByte(rootType) || rootType != 10 || !readString(rootName))
            return false;
        return readCompound(inventory, 0);
    }

  private:
    bool readByte(quint8 &value)
    {
        if (m_offset >= m_data.size())
            return false;
        value = static_cast<quint8>(m_data.at(m_offset++));
        return true;
    }

    bool readUnsignedShort(quint16 &value)
    {
        quint8 high = 0;
        quint8 low = 0;
        if (!readByte(high) || !readByte(low))
            return false;
        value = (static_cast<quint16>(high) << 8) | low;
        return true;
    }

    bool readInt(qint32 &value)
    {
        quint8 bytes[4]{};
        for (quint8 &byte : bytes)
        {
            if (!readByte(byte))
                return false;
        }
        const quint32 bits = (static_cast<quint32>(bytes[0]) << 24) |
                             (static_cast<quint32>(bytes[1]) << 16) |
                             (static_cast<quint32>(bytes[2]) << 8) | bytes[3];
        value = static_cast<qint32>(bits);
        return true;
    }

    bool readString(QString &value)
    {
        quint16 length = 0;
        if (!readUnsignedShort(length) || m_offset + length > m_data.size())
            return false;
        value = QString::fromUtf8(m_data.constData() + m_offset, length);
        m_offset += length;
        return true;
    }

    bool skipBytes(qsizetype count)
    {
        if (count < 0 || count > m_data.size() - m_offset)
            return false;
        m_offset += count;
        return true;
    }

    bool readCompound(QVariantList &inventory, int depth)
    {
        if (depth > MaxNestingDepth)
            return false;

        while (true)
        {
            quint8 type = 0;
            if (!readByte(type))
                return false;
            if (type == 0)
                return true;

            QString name;
            if (!readString(name))
                return false;
            if (name == QStringLiteral("Inventory") && type == 9)
            {
                if (!readInventoryList(inventory, depth + 1))
                    return false;
            }
            else if (!skipPayload(type, depth + 1))
            {
                return false;
            }
        }
    }

    bool readInventoryList(QVariantList &inventory, int depth)
    {
        quint8 elementType = 0;
        qint32 length = 0;
        if (depth > MaxNestingDepth || !readByte(elementType) || !readInt(length) || length < 0 ||
            length > MaxCollectionSize)
            return false;

        for (qint32 index = 0; index < length; ++index)
        {
            if (elementType == 10)
            {
                QVariantMap item;
                if (!readItem(item, depth + 1))
                    return false;
                if (!item.value(QStringLiteral("id")).toString().isEmpty())
                    inventory.append(item);
            }
            else if (!skipPayload(elementType, depth + 1))
            {
                return false;
            }
        }
        return true;
    }

    bool readItem(QVariantMap &item, int depth)
    {
        if (depth > MaxNestingDepth)
            return false;

        while (true)
        {
            quint8 type = 0;
            if (!readByte(type))
                return false;
            if (type == 0)
                return true;

            QString name;
            if (!readString(name))
                return false;

            if (name == QStringLiteral("id") && type == 8)
            {
                QString id;
                if (!readString(id))
                    return false;
                item.insert(name, id);
            }
            else if ((name == QStringLiteral("Count") || name == QStringLiteral("count")) &&
                     type == 1)
            {
                quint8 count = 0;
                if (!readByte(count))
                    return false;
                item.insert(QStringLiteral("Count"), static_cast<qint8>(count));
            }
            else if ((name == QStringLiteral("Count") || name == QStringLiteral("count")) &&
                     type == 3)
            {
                qint32 count = 0;
                if (!readInt(count))
                    return false;
                item.insert(QStringLiteral("Count"), count);
            }
            else if (name == QStringLiteral("Slot") && type == 1)
            {
                quint8 slot = 0;
                if (!readByte(slot))
                    return false;
                item.insert(name, static_cast<qint8>(slot));
            }
            else if (name == QStringLiteral("Slot") && type == 2)
            {
                quint16 slot = 0;
                if (!readUnsignedShort(slot))
                    return false;
                item.insert(name, static_cast<qint16>(slot));
            }
            else
            {
                if (!skipPayload(type, depth + 1))
                    return false;
            }
        }
    }

    bool skipPayload(quint8 type, int depth)
    {
        if (depth > MaxNestingDepth)
            return false;

        switch (type)
        {
        case 1:
            return skipBytes(1);
        case 2:
            return skipBytes(2);
        case 3:
        case 5:
            return skipBytes(4);
        case 4:
        case 6:
            return skipBytes(8);
        case 7:
        case 11:
        case 12:
        {
            qint32 length = 0;
            if (!readInt(length) || length < 0 || length > MaxCollectionSize)
                return false;
            const qsizetype elementSize = type == 7 ? 1 : (type == 11 ? 4 : 8);
            return skipBytes(static_cast<qsizetype>(length) * elementSize);
        }
        case 8:
        {
            QString ignored;
            return readString(ignored);
        }
        case 9:
        {
            quint8 elementType = 0;
            qint32 length = 0;
            if (!readByte(elementType) || !readInt(length) || length < 0 ||
                length > MaxCollectionSize || (length > 0 && elementType == 0))
                return false;
            for (qint32 index = 0; index < length; ++index)
            {
                if (!skipPayload(elementType, depth + 1))
                    return false;
            }
            return true;
        }
        case 10:
        {
            while (true)
            {
                quint8 childType = 0;
                if (!readByte(childType))
                    return false;
                if (childType == 0)
                    return true;
                QString ignored;
                if (!readString(ignored) || !skipPayload(childType, depth + 1))
                    return false;
            }
        }
        default:
            return false;
        }
    }

    const QByteArray &m_data;
    qsizetype m_offset = 0;
};
} // namespace

QVariantList readPlayerInventory(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() <= 0 || file.size() > MaxCompressedSize)
        return {};

    const QByteArray uncompressed = decompressNbt(file.readAll());
    if (uncompressed.isEmpty())
        return {};

    QVariantList inventory;
    NbtReader reader(uncompressed);
    return reader.readInventory(inventory) ? inventory : QVariantList{};
}
