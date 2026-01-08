#ifndef MAIN_H
#define MAIN_H

#include "core/Controller.h"
#include <version.h>

#ifdef GAGGIMATE_USE_LOCAL_BRIDGE
    #include "ControllerConfig.h"
    #include "GaggiMateController.h"
#endif

extern Controller controller;

#endif // MAIN_H
