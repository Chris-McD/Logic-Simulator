#include "save.h"

#include <fstream>
#include <nlohmann/json.hpp>

#include "app/circuitscene/circuitscene.h"
#include "utils.h"

using json = nlohmann::json;

NLOHMANN_JSON_SERIALIZE_ENUM
(BasicComponents
  {
    {BasicComponents::INVALID, "INVALID"},
    {BasicComponents::AND, "AND"},
    {BasicComponents::OR, "OR"},
    {BasicComponents::NOT, "NOT"},
    {BasicComponents::NAND, "NAND"},
    {BasicComponents::LED, "LED"},
    {BasicComponents::SWITCH, "SWITCH"},
    {BasicComponents::BUFFER, "BUFFER"},
    {BasicComponents::CONTROLLED_BUFFER, "CONTROLLED_BUFFER"},
    {BasicComponents::NOR, "NOR"},
    {BasicComponents::XOR, "XOR"},
    {BasicComponents::XNOR, "XNOR"},
    {BasicComponents::CONTROLLED_INVERTER, "CONTROLLED_INVERTER"},
    {BasicComponents::EVEN_PARITY, "EVEN_PARITY"},
    {BasicComponents::ODD_PARITY, "ODD_PARITY"}
  }
 )

bool saveCircuit(const CircuitScene &scene, const std::string &path)
{
    // init json object
    json file;

    // add header / metadata
    file["format"] = "logisim-save";
    file["version"] = 1;
    file["name"] = "main";

    /*
     * PSEUDOCODE: components
     *
     *   comps = scene.components()
     *   make a map  QtComponent* -> int  (the index each one gets in the file)
     *   file["components"] = empty json array
     *
     *   for i, c in comps:
     *       map[c] = i
     *       entry = json object
     *       entry.kind  = c's kind as a string        (c->kind())
     *       entry.label = c's label                   (c->label())
     *       entry.pos   = [x, y]                      (c->pos().x(), c->pos().y())
     *       if c is a SWITCH:
     *           entry.on = is c's state ON?           (c->get_state())
     *       append entry to file["components"]
     */
    comps.CircuitScene.QtComponent()
    {

   }

    /*
     * PSEUDOCODE: wires
     *
     *   file["wires"] = empty json array
     *
     *   for c in comps:
     *       for out in c's output pins:               (c->outputPins())
     *           for w in out's wires:                 (out->wires())
     *               a = w->from(), b = w->to()        (both are QtPin*)
     *               entry.from = { comp: map[a->owner()], pin: a->index() }
     *               entry.to   = { comp: map[b->owner()], pin: b->index() }
     *               append entry to file["wires"]
     *
     *   only walk OUTPUT pins: every wire starts at exactly one output pin,
     *   so each wire is written once
     */

    /*
     * PSEUDOCODE: write the file
     *
     *   open an std::ofstream on path
     *   if it didn't open: return false
     *   write file.dump(4) to it      (4 = indent, so the file is readable)
     *   return true
     */

    (void)scene;
    (void)path;
    return false;
}

bool loadCircuit(CircuitScene &scene, const std::string &path)
{
    /*
     * PSEUDOCODE: read the file
     *
     *   open an std::ifstream on path, return false if it didn't open
     *   parse it into a json object
     *       (json::parse throws on bad input; either wrap it in try/catch,
     *        or call json::parse(in, nullptr, false) and check is_discarded())
     *   if file["format"] isn't "logisim-save": return false
     */

    /*
     * PSEUDOCODE: rebuild components
     *
     *   scene.clearCircuit()
     *   built = empty list of QtComponent*
     *
     *   for entry in file["components"]:
     *       kind  = entry.kind turned back into BasicComponents
     *       label = entry.label
     *       if kind is SWITCH:  c = new QtSwitch(label)
     *       elif kind is LED:   c = new QtLed(label)
     *       else:               c = new QtComponent(kind, label)
     *       scene.addComponent(c, QPointF(entry.pos[0], entry.pos[1]))
     *       if entry has "on" and it is true: c->set(State::ON)
     *       append c to built      <- built[i] is the component saved at index i
     */

    /*
     * PSEUDOCODE: rebuild wires
     *
     *   for entry in file["wires"]:
     *       a = built[entry.from.comp], b = built[entry.to.comp]
     *       skip if either index is out of range (damaged file)
     *       scene.connectPins(a->outputPin(entry.from.pin),
     *                         b->inputPin(entry.to.pin))
     *
     *   scene.simulate()
     *   return true
     */

    (void)scene;
    (void)path;
    return false;
}
