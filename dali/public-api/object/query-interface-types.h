#ifndef DALI_QUERY_INTERFACE_TYPES_H
#define DALI_QUERY_INTERFACE_TYPES_H

/*
 * Copyright (c) 2026 Samsung Electronics Co., Ltd.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 *
 */

// INTERNAL INCLUDES
#include <dali/public-api/common/dali-common.h>

/**
 * @brief Marks an interface for discovery by QueryInterface.
 *
 * Declare public pure virtual methods, no data members, and a protected
 * non-virtual destructor. Include the generated metadata header after the
 * declaration. The build must scan implementations and link their generated
 * registrations. This annotation has no effect on normal C++ object layout.
 *
 * @SINCE_3_0.3
 * @ingroup dali_core_object
 * @see Dali::QueryInterface
 */
#if defined(DALI_QUERY_INTERFACE_GENERATOR) && defined(__clang__)
#define DALI_QUERY_INTERFACE [[clang::annotate("dali_query_interface")]]
#else
#define DALI_QUERY_INTERFACE
#endif

#endif // DALI_QUERY_INTERFACE_TYPES_H
