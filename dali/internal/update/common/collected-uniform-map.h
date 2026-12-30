#ifndef DALI_INTERNAL_SCENE_GRAPH_COLLECTED_UNIFORM_MAP_H
#define DALI_INTERNAL_SCENE_GRAPH_COLLECTED_UNIFORM_MAP_H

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
 */

// INTERNAL INCLUDES
#include <dali/internal/update/common/uniform-map.h>
#include <dali/public-api/common/dali-vector.h>

namespace DALI_NAMESPACE
{
namespace Internal
{
namespace SceneGraph
{
/**
 * Class to collect uniform mappings together into a new map.
 * Distinct from UniformMap, as it doesn't need the observation/lifecycle
 * overhead.
 *
 * It has a counter that increments each time it's changed, which
 * allows a client to know if it's been modified since the last time
 * the client checked.
 */
struct CollectedUniformMap
{
  /**
   * Constructor
   */
  CollectedUniformMap() = default;

  /**
   * Destructor
   */
  ~CollectedUniformMap() = default;

  /**
   * @brief Rebuilds the mappings in UniformMap::ConstStringComparator order.
   * @param[in] rendererMap Renderer mappings, which take precedence over shader mappings.
   * @param[in] shaderMap Shader mappings, or nullptr if the renderer has no shader.
   */
  void Collect(const UniformMap& rendererMap, const UniformMap* shaderMap);

  /**
   * @return the count of the number of mappings
   */
  inline UniformMap::SizeType Count() const
  {
    return static_cast<UniformMap::SizeType>(mUniformMap.Size());
  }

  /**
   * @brief Gets the revision of the collected mappings.
   * @return The change counter incremented by each collection.
   */
  inline UniformMap::SizeType GetChangeCounter() const
  {
    return mChangeCounter;
  }

  Dali::Vector<UniformPropertyMapping> mUniformMap;        ///< Unique mappings sorted by UniformMap::ConstStringComparator.
  UniformMap::SizeType                 mChangeCounter{0u}; ///< The change counter
};

} // namespace SceneGraph
} // namespace Internal
} //namespace DALI_NAMESPACE

#endif // DALI_INTERNAL_SCENE_GRAPH_COLLECTED_UNIFORM_MAP_H
