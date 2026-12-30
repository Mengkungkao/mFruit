#include "pinlist.h"

#include <QRegularExpression>

using namespace Qt::StringLiterals;

namespace {

// Why nobody may take it, or "".
QString lockOf(const PinList::Pin &pin)
{
    // A HAT says on these two what it is; nothing else goes on them.
    if (pin.functions.contains(u"ID_SD"_s) || pin.functions.contains(u"ID_SC"_s))
        return u"hat"_s;
    const bool other = pin.mode == u"other"_s;
    if (!other && pin.user.isEmpty())
        return {};
    static const QRegularExpression i2c(u"SDA|SCL"_s);
    static const QRegularExpression spi(u"SPI|MOSI|MISO|SCLK"_s);
    static const QRegularExpression serial(u"TXD|RXD"_s);
    const QString has = pin.function + u' ' + pin.user.toUpper();
    if (has.contains(i2c))
        return u"i2c"_s;
    if (has.contains(spi))
        return u"spi"_s;
    if (has.contains(serial))
        return u"serial"_s;
    return other ? u"function"_s : u"program"_s;
}

QString stateOf(const PinList::Pin &pin)
{
    if (pin.gpio < 0)
        return pin.name == u"GND"_s ? u"ground"_s : u"power"_s;
    if (!pin.mine.isEmpty())
        return u"mine"_s;
    if (!lockOf(pin).isEmpty())
        return u"locked"_s;
    return pin.mode.isEmpty() ? u"unknown"_s : u"free"_s;
}

} // namespace

void PinList::setHeader(const QList<Pin> &pins)
{
    beginResetModel();
    m_pins = pins;
    endResetModel();
}

void PinList::look(const QJsonObject &pins)
{
    for (auto it = pins.begin(); it != pins.end(); ++it) {
        const int row = rowOf(it.key().toInt());
        if (row < 0)
            continue;
        const QJsonObject now = it.value().toObject();
        Pin &pin = m_pins[row];
        const int level = now.value(u"level").toInt(-1);
        const QString mode = now.value(u"mode").toString();
        const QString function = now.value(u"function").toString();
        const QString user = now.value(u"user").toString();
        if (level == pin.level && mode == pin.mode && function == pin.function && user == pin.user)
            continue;
        pin.level = level;
        pin.mode = mode;
        pin.function = function;
        pin.user = user;
        changed(row);
    }
}

void PinList::setMine(int gpio, const QVariantMap &mine)
{
    const int row = rowOf(gpio);
    if (row < 0 || m_pins.at(row).mine == mine)
        return;
    m_pins[row].mine = mine;
    changed(row);
}

void PinList::setProgram(int gpio, const QString &file, const QString &program)
{
    const int row = rowOf(gpio);
    if (row < 0)
        return;
    m_pins[row].file = file;
    m_pins[row].program = program;
    changed(row);
}

QList<int> PinList::gpios() const
{
    QList<int> gpios;
    for (const Pin &pin : m_pins) {
        if (pin.gpio >= 0)
            gpios << pin.gpio;
    }
    return gpios;
}

QList<int> PinList::mine() const
{
    QList<int> gpios;
    for (const Pin &pin : m_pins) {
        if (!pin.mine.isEmpty())
            gpios << pin.gpio;
    }
    return gpios;
}

QVariantMap PinList::pin(int number) const
{
    for (const Pin &pin : m_pins) {
        if (pin.number != number)
            continue;
        QVariantMap all{{u"as"_s, QString()}};
        all.insert(pin.mine);
        all.insert({{u"number"_s, pin.number},
                    {u"name"_s, pin.name},
                    {u"gpio"_s, pin.gpio},
                    {u"functions"_s, pin.functions.join(u", "_s)},
                    {u"state"_s, stateOf(pin)},
                    {u"lock"_s, lockOf(pin)},
                    {u"user"_s, pin.user},
                    {u"level"_s, pin.level},
                    {u"file"_s, pin.file},
                    {u"program"_s, pin.program}});
        return all;
    }
    return {};
}

QVariantMap PinList::pinOfGpio(int gpio) const
{
    const int row = rowOf(gpio);
    return row < 0 ? QVariantMap() : pin(m_pins.at(row).number);
}

int PinList::withFunction(const QString &function) const
{
    for (const Pin &pin : m_pins) {
        if (pin.functions.contains(function))
            return pin.number;
    }
    return 0;
}

int PinList::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_pins.size());
}

QVariant PinList::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid))
        return {};
    const Pin &pin = m_pins.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case NameRole:
        return pin.name;
    case NumberRole:
        return pin.number;
    case StateRole:
        return stateOf(pin);
    case LevelRole:
        return pin.level;
    case AsRole:
        return pin.mine.value(u"as"_s).toString();
    case ValueRole:
        return pin.mine.value(u"value"_s, 0.0).toDouble();
    default:
        return {};
    }
}

QHash<int, QByteArray> PinList::roleNames() const
{
    // Not "state", which every Item has.
    return {{NumberRole, "number"}, {NameRole, "name"},        {StateRole, "pinState"},
            {LevelRole, "level"},   {AsRole, "usedAs"},        {ValueRole, "value"}};
}

int PinList::rowOf(int gpio) const
{
    if (gpio < 0)
        return -1;
    for (int row = 0; row < m_pins.size(); ++row) {
        if (m_pins.at(row).gpio == gpio)
            return row;
    }
    return -1;
}

void PinList::changed(int row)
{
    Q_EMIT dataChanged(index(row), index(row));
    Q_EMIT pinChanged(m_pins.at(row).number);
}
