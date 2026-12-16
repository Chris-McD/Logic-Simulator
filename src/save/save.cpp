/****************************************************************************
 *
 * @file save.cpp
 * @author B. Landis
 * @date 2026-10-28
 *
 * @details
 * Implements circuitToJson()/circuitFromJson() and the saveCircuit()/
 * loadCircuit() file wrappers. See save.h for the format.
 *
 ****************************************************************************/
#include "save/save.h"
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <optional>
#include "core/utils.h"
#include "ui/circuitscene/circuitscene.h"
#include "ui/qtwrappers/qtcircuit/qtcircuit.h"
#include "ui/subcircuit/subcircuit-json.h"
#include "ui/subcircuit/subcircuitlibrary.h"


namespace
{

/****************************************************************************
 * Names each kind is written as in the file
 ****************************************************************************/
const std::pair<BasicComponents, const char*> K_KIND_NAMES[] = {
    {BasicComponents::QTCIRCUIT, "QTCIRCUIT"},
    {BasicComponents::LED, "LED"},
    {BasicComponents::SWITCH, "SWITCH"},
    {BasicComponents::NOT, "NOT"},
    {BasicComponents::BUFFER, "BUFFER"},
    {BasicComponents::CONTROLLED_BUFFER, "CONTROLLED_BUFFER"},
    {BasicComponents::CONTROLLED_INVERTER, "CONTROLLED_INVERTER"},
    {BasicComponents::AND, "AND"},
    {BasicComponents::NAND, "NAND"},
    {BasicComponents::OR, "OR"},
    {BasicComponents::NOR, "NOR"},
    {BasicComponents::XOR, "XOR"},
    {BasicComponents::XNOR, "XNOR"},
    {BasicComponents::EVEN_PARITY, "EVEN_PARITY"},
    {BasicComponents::ODD_PARITY, "ODD_PARITY"},
};

QString kindToString(BasicComponents kind)
{
    for (const auto& [k, name] : K_KIND_NAMES)
    {
        if (k == kind)
        {
            return QString::fromLatin1(name);
        }
    }
    return QStringLiteral("INVALID");
}

// std::nullopt for names not in the table (bad data in the file)
std::optional<BasicComponents> kindFromString(const QString& s)
{
    for (const auto& [k, name] : K_KIND_NAMES)
    {
        if (s == QLatin1String(name))
        {
            return k;
        }
    }
    return std::nullopt;
}

/****************************************************************************
 * Names each facing is written as in the file
 ****************************************************************************/
const std::pair<Facing, const char*> K_FACING_NAMES[] = {
    {Facing::EAST, "EAST"},
    {Facing::SOUTH, "SOUTH"},
    {Facing::WEST, "WEST"},
    {Facing::NORTH, "NORTH"},
};

QString facingToString(Facing f)
{
    for (const auto& [k, name] : K_FACING_NAMES)
    {
        if (k == f)
        {
            return QString::fromLatin1(name);
        }
    }
    return QStringLiteral("EAST");
}

// Missing or unknown names load as East, so files saved before facing was
// added (and damaged files) still open
Facing facingFromString(const QString& s)
{
    for (const auto& [k, name] : K_FACING_NAMES)
    {
        if (s == QLatin1String(name))
        {
            return k;
        }
    }
    return Facing::EAST;
}

/****************************************************************************
 * One end of a wire: { "comp": index in "components", "pin": pin index }
 ****************************************************************************/
QJsonObject pinRef(const QHash<const QtComponent*, int>& index,
                   const QtPin* pin)
{
    return QJsonObject {
        {"comp", index.value(pin->owner(), -1)},
        {"pin", pin->index()},
    };
}

} // namespace

QByteArray circuitToJson(const CircuitScene& scene,
                         const SubcircuitLibrary* library)
{
    QJsonObject file;

    // header / metadata
    file["format"] = K_CIRCUIT_FORMAT;
    file["version"] = 1;
    file["name"] = "main";

    // components, remembering the index each one gets in the file
    // components() is newest first, save oldest first so a loaded file
    // re-saves in the same order
    QList<QtComponent*> comps = scene.components();
    std::reverse(comps.begin(), comps.end());
    QHash<const QtComponent*, int> index;
    QJsonArray components;

    for (int i = 0; i < comps.size(); ++i)
    {
        const QtComponent* c = comps[i];
        index[c] = i;

        QJsonObject entry;
        entry["kind"] = kindToString(c->kind());
        entry["label"] = QString::fromStdString(c->label());
        entry["pos"] = QJsonArray {c->pos().x(), c->pos().y()};
        entry["facing"] = facingToString(c->facing());
        if (c->kind() == BasicComponents::SWITCH)
        {
            entry["on"] = c->get_state() == State::ON;
        }
        if (const auto* circuit = dynamic_cast<const QtCircuit*>(c))
        {
            entry["definition"] = subcircuitToJson(circuit->definition());
        }

        components.append(entry);
    }
    file["components"] = components;

    // wires: every wire starts at exactly one output pin, so walking only
    // output pins writes each wire once
    QJsonArray wires;
    for (const QtComponent* c : comps)
    {
        for (const QtPin* out : c->outputPins())
        {
            for (const QtWire* w : out->wires())
            {
                wires.append(QJsonObject {
                    {"from", pinRef(index, w->from())},
                    {"to", pinRef(index, w->to())},
                });
            }
        }
    }

    file["wires"] = wires;

    if (library)
    {
        QJsonArray defs;
        for (const SubcircuitDef& def : library->definitions())
        {
            defs.append(subcircuitToJson(def));
        }
        file["subcircuits"] = defs;
    }

    return QJsonDocument(file).toJson(QJsonDocument::Indented);
}

bool saveCircuit(const CircuitScene& scene, const std::string& path,
                 const SubcircuitLibrary* library)
{
    QFile out(QString::fromStdString(path));
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        return false;
    }
    out.write(circuitToJson(scene, library));
    return true;
}

bool circuitFromJson(CircuitScene& scene, const QByteArray& json,
                     SubcircuitLibrary* library)
{
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject())
    {
        return false;
    }
    const QJsonObject file = doc.object();
    if (file["format"].toString() != QLatin1String(K_CIRCUIT_FORMAT))
    {
        return false;
    }
    // Loading a file is not an undoable edit: wipe the circuit and the undo
    // history, then rebuild with the raw do*() operations so nothing is
    // pushed onto the undo stack.
    scene.resetCircuit();

    // The library first, so a named definition wins over an instance that
    // was edited on its own (instances only fill in names it lacks)
    if (library)
    {
        library->clear();
        for (const QJsonValueConstRef& v : file["subcircuits"].toArray())
        {
            if (const auto def = subcircuitFromJson(v.toObject()))
            {
                library->add(*def);
            }
        }
    }

    // rebuild components, built[i] is the component saved at index i
    QList<QtComponent*> built;

    for (const QJsonValueConstRef& v : file["components"].toArray())
    {
        const QJsonObject entry = v.toObject();
        const std::optional<BasicComponents> kind =
            kindFromString(entry["kind"].toString());
        const std::string label = entry["label"].toString().toStdString();
        const QJsonArray pos = entry["pos"].toArray();

        // keep the slot so later indices still line up with the file
        if (!kind)
        {
            built.append(nullptr);
            continue;
        }

        QtComponent* c;
        if (*kind == BasicComponents::QTCIRCUIT)
        {
            const std::optional<SubcircuitDef> def =
                subcircuitFromJson(entry["definition"].toObject());
            if (!def)
            {
                built.append(nullptr);
                continue;
            }
            c = new QtCircuit(*def);
            c->setLabel(entry["label"].toString());
            if (library)
            {
                library->add(*def); // no-op if the name is already there
            }
        }
        else if (*kind == BasicComponents::SWITCH)
        {
            c = new QtSwitch(label);
        }
        else if (*kind == BasicComponents::LED)
        {
            c = new QtLed(label);
        }
        else
        {
            c = new QtGate(*kind, label);
        }

        c->setFacing(facingFromString(entry["facing"].toString()));
        scene.doAddComponent(c, QPointF(pos[0].toDouble(), pos[1].toDouble()));
        if (entry["on"].toBool())
        {
            if (auto* sw = dynamic_cast<QtSwitch*>(c))
            {
                scene.doToggleSwitch(sw, State::ON);
            }
        }
        built.append(c);
    }

    // rebuild wires, skipping any that point outside the file (damaged file)
    for (const QJsonValue v : file["wires"].toArray())
    {
        const QJsonObject from = v["from"].toObject();
        const QJsonObject to = v["to"].toObject();

        const QtComponent* a = built.value(from["comp"].toInt(-1));
        const QtComponent* b = built.value(to["comp"].toInt(-1));
        if (!a || !b)
        {
            continue;
        }
        QtPin* out = a->outputPin(from["pin"].toInt());
        QtPin* inp = b->inputPin(to["pin"].toInt());
        if (!out || !inp)
        {
            continue;
        }
        scene.doConnect(out, inp);
    }

    scene.simulate();
    return true;
}

bool loadCircuit(CircuitScene& scene, const std::string& path,
                 SubcircuitLibrary* library)
{
    QFile in(QString::fromStdString(path));
    if (!in.open(QIODevice::ReadOnly))
    {
        return false;
    }

    return circuitFromJson(scene, in.readAll(), library);
}
