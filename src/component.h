// ------------------------
//
//  Author : Brysen Landis
//
//  File : component.h
//
// ------------------------


#pragma once

#include <string>
#include "utils.h"

class Net;

class Component
{
  public:
    explicit Component(std::string name)
    : name_(std::move(name))
    {}
    virtual ~Component() = default;
    
    // components are held by pointer and referenced by nets
    Component(const Component&) = delete;
    Component& operator=(const Component&) = delete;

    // reads its input nets, writes its output nets
    // returns true if it changed a net's state.
    virtual void evaluate() = 0;
    // puts every attached net back to U before a fresh run of circuit. 
    virtual void reset() = 0;

    const std::string& get_name() const { return name_; }
    virtual std::string type() const = 0; // "AND", "OR", "INPUT_PIN", etc.

  protected:
    std::string name_;
};
