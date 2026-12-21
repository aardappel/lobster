// Copyright 2014 Wouter van Oortmerssen. All rights reserved.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#ifndef LOBSTER_TONATIVE
#define LOBSTER_TONATIVE

#include "lobster/natreg.h"

namespace lobster {

inline bool RunWithExports(const char **names, vector<void *> &exports, string &error,
                           const function<bool (void **)> &runf) {
    for (size_t i = 0; i < exports.size(); i++) {
        if (!exports[i]) {
            error += cat("cannot find export \"", names[i], "\"\n");
            return false;
        }
    }
    return runf(exports.data());
}

extern bool RunTCC(const char *source,
                   const char *object_name /* save instead of run if non-null */,
                   string &error,
                   const void **imports,
                   const char **export_names,
                   const JitOptions &jit_options,
                   function<bool (void **)> runf);

extern bool RunMIR(const char *source,
                   const char *object_name /* save instead of run if non-null */,
                   string &error,
                   const void **imports,
                   const char **export_names,
                   const JitOptions &jit_options,
                   function<bool (void **)> runf);

inline bool RunC(const char *source,
                 const char *object_name,
                 string &error,
                 const void **imports,
                 const char **export_names,
                 const JitOptions &jit_options,
                 function<bool (void **)> runf) {
    return jit_options.mir
        ? RunMIR(source, object_name, error, imports, export_names, jit_options, std::move(runf))
        : RunTCC(source, object_name, error, imports, export_names, jit_options, std::move(runf));
}

}  // namespace lobster;

#endif  // LOBSTER_TONATIVE
