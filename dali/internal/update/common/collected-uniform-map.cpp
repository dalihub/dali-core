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

// CLASS HEADER
#include <dali/internal/update/common/collected-uniform-map.h>

namespace DALI_NAMESPACE::Internal::SceneGraph
{
void CollectedUniformMap::Collect(const UniformMap& rendererMap, const UniformMap* shaderMap)
{
  const auto rendererCount = rendererMap.Count();
  const auto shaderCount   = shaderMap ? shaderMap->Count() : 0u;
  mUniformMap.Clear();
  mUniformMap.Reserve(rendererCount + shaderCount);
  ++mChangeCounter;

  // Empty maps may have no backing container.
  if(rendererCount == 0u && shaderCount == 0u)
  {
    return;
  }

  if(rendererCount == 0u || shaderCount == 0u)
  {
    const auto& source = rendererCount ? rendererMap : *shaderMap;
    for(const auto& entry : source.GetUniformMapContainer())
    {
      mUniformMap.PushBack(entry.second);
    }
    return;
  }

  const auto&                             shaderMappings = shaderMap->GetUniformMapContainer();
  auto                                    shader         = shaderMappings.begin();
  const UniformMap::ConstStringComparator compare;
  for(const auto& renderer : rendererMap.GetUniformMapContainer())
  {
    while(shader != shaderMappings.end() && compare(shader->first, renderer.first))
    {
      mUniformMap.PushBack(shader->second);
      ++shader;
    }
    if(shader != shaderMappings.end() && shader->first == renderer.first)
    {
      ++shader;
    }
    mUniformMap.PushBack(renderer.second);
  }

  for(; shader != shaderMappings.end(); ++shader)
  {
    mUniformMap.PushBack(shader->second);
  }
}

} // namespace DALI_NAMESPACE::Internal::SceneGraph
