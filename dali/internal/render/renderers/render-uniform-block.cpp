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
#include <dali/internal/render/renderers/render-uniform-block.h>

// EXTERNAL INCLUDES
#include <algorithm>
#include <utility>

// INTERNAL INCLUDES
#include <dali/integration-api/debug.h>
#include <dali/internal/common/hash-utils.h>
#include <dali/internal/render/renderers/uniform-buffer-view.h>
#include <dali/internal/render/shaders/program.h>

namespace DALI_NAMESPACE::Internal::Render
{
UniformBlock::~UniformBlock()
{
  // Remove observers.
  ProgramDestroyed(nullptr);
}

void UniformBlock::WriteUniforms(ProgramIndex programIndex, Render::UniformBufferView& ubo)
{
  for(const auto& uniform : mUniformIndexMaps[programIndex])
  {
    uniform.Write(ubo);
  }
}

void UniformBlock::OnMappingChanged()
{
  // Clear cached mappings
  ProgramDestroyed(nullptr);
}

void UniformBlock::ProgramDestroyed(const Program* program)
{
  if(!mProgramToUniformIndexMap.empty())
  {
    // Destroy whole mProgramToUniformIndexMap and mUniformIndexMaps container.
    // It will be re-created at next render time.
    // Note : Destroy the program will be happened at RenderManager::PostRender().
    //        Also, OnMappingChanged() called at RenderManager::PreRender().
    //        We don't worry about the mProgramToUniformIndexMap and mUniformIndexMaps become invalidated after this call.

    for(auto& iter : mProgramToUniformIndexMap)
    {
      if(iter.first != program)
      {
        Program* mutableProgram = const_cast<Program*>(iter.first);
        mutableProgram->RemoveLifecycleObserver(*this);
      }
    }

    mProgramToUniformIndexMap.clear();
    mProgramToUniformIndexMap.rehash(0u);
    mLayoutIndices.clear();
    mLayoutIndices.rehash(0u);
    mUniformIndexMaps.clear();
  }
}

UniformBlock::ProgramIndex UniformBlock::GetProgramIndex(const Program& program, uint32_t blockIndex)
{
  auto it = mProgramToUniformIndexMap.find(&program);
  if(it != mProgramToUniformIndexMap.end())
  {
    return it->second;
  }

  ProgramIndex programIndex = static_cast<ProgramIndex>(mUniformIndexMaps.size());
  const auto&  requirements = program.GetUniformBlocksMemoryRequirements();
  DALI_ASSERT_DEBUG(blockIndex < requirements.blockCount && requirements.sharedBlockNameHash[blockIndex] == mNameHash);

  UniformIndexMappings currentUniformIndexMap;
  const auto&          uniformMap = GetUniformMap();
  if(uniformMap.Count() > 0u)
  {
    currentUniformIndexMap.reserve(uniformMap.Count());
    for(const auto& entry : uniformMap.GetUniformMapContainer())
    {
      const auto&           mapping = entry.second;
      Graphics::UniformInfo info{};
      if(!program.GetUniformInBlock(entry.first.GetStringView(), mapping.uniformNameHash, mapping.uniformNameHashNoArray, blockIndex, info))
      {
        continue;
      }

      ResolvedUniform uniform;
      if(uniform.Resolve(*mapping.propertyPtr, info, mapping.arrayIndex, requirements.blockSize[blockIndex]))
      {
        currentUniformIndexMap.push_back(uniform);
      }
    }
  }

  // Different programs can select different properties at the same byte offset.
  const auto MatchesLayout = [&](ProgramIndex index)
  {
    const auto& cached = mUniformIndexMaps[index];
    return std::equal(currentUniformIndexMap.begin(), currentUniformIndexMap.end(), cached.begin(), cached.end(), [](const auto& lhs, const auto& rhs)
    {
      return lhs.propertyValue == rhs.propertyValue &&
             lhs.offset == rhs.offset &&
             lhs.matrixStride == rhs.matrixStride;
    });
  };

  // Most blocks have only one layout. Build the index only when a second distinct layout appears.
  // DevNote : Most of cases will be mUniformIndexMaps.size() == 1u. So we check it first to avoid hashing.
  if(mUniformIndexMaps.size() == 1u && MatchesLayout(0u))
  {
    programIndex = 0u;
  }
  else if(!mUniformIndexMaps.empty())
  {
    const auto LayoutHash = [](const UniformIndexMappings& mappings)
    {
      Hash hash = HashUtils::INITIAL_HASH_VALUE;
      for(const auto& uniform : mappings)
      {
        HashUtils::HashRawValue(uniform.propertyValue, hash);
        HashUtils::HashRawValue(uniform.offset, hash);
        HashUtils::HashRawValue(uniform.matrixStride, hash);
      }
      return hash;
    };

    if(mUniformIndexMaps.size() == 1u)
    {
      // The first layout was cached without hashing it.
      mLayoutIndices[LayoutHash(mUniformIndexMaps.front())].push_back(0u);
    }

    auto& candidates = mLayoutIndices[LayoutHash(currentUniformIndexMap)];
    for(ProgramIndex candidate : candidates)
    {
      if(MatchesLayout(candidate))
      {
        programIndex = candidate;
        break;
      }
    }
    if(programIndex == mUniformIndexMaps.size())
    {
      candidates.push_back(programIndex);
    }
  }

  if(programIndex == mUniformIndexMaps.size())
  {
    mUniformIndexMaps.emplace_back(std::move(currentUniformIndexMap));
  }

  // Add observer to ensure cached index map cleared.
  {
    Program* mutableProgram = const_cast<Program*>(&program);
    mutableProgram->AddLifecycleObserver(*this);
  }
  mProgramToUniformIndexMap.emplace(&program, programIndex);

  return programIndex;
}

} //namespace DALI_NAMESPACE::Internal::Render
