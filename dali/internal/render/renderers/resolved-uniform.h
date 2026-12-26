#ifndef DALI_INTERNAL_RESOLVED_UNIFORM_H
#define DALI_INTERNAL_RESOLVED_UNIFORM_H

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

// EXTERNAL INCLUDES
#include <cstdint>

// INTERNAL INCLUDES
#include <dali/graphics-api/graphics-types.h>
#include <dali/internal/event/common/property-input-impl.h>
#include <dali/internal/render/renderers/uniform-buffer-view.h>

namespace DALI_NAMESPACE::Internal::Render
{
/**
 * @brief A dynamic property and its final write location within a uniform block.
 */
struct ResolvedUniform
{
  /**
   * @brief Resolve the array element and check the entire write against the block size.
   * @param[in] property Property supplying the current value at draw time.
   * @param[in] info Reflected uniform layout.
   * @param[in] arrayIndex Element selected by the property name.
   * @param[in] blockSize Size of the destination block in bytes.
   * @return True if the write fits, false for an invalid index or out-of-bounds write.
   */
  bool Resolve(const PropertyInputImpl& property, const Graphics::UniformInfo& info, int32_t arrayIndex, uint32_t blockSize)
  {
    if(arrayIndex < 0 || (arrayIndex > 0 && static_cast<uint32_t>(arrayIndex) >= info.elementCount))
    {
      return false;
    }

    const auto     size        = property.GetValueSize();
    const auto     stride      = info.elementStride ? info.elementStride : size;
    const uint64_t destination = info.offset + static_cast<uint64_t>(stride) * static_cast<uint32_t>(arrayIndex);
    propertyValue              = &property;
    matrixStride               = info.matrixStride;
    const uint32_t rows        = MatrixRows();
    const uint64_t span        = rows ? static_cast<uint64_t>(rows - 1u) * matrixStride + sizeof(float) * rows : size;
    if(destination + span > blockSize)
    {
      return false;
    }
    offset = static_cast<uint32_t>(destination);
    return true;
  }

  /**
   * @brief Write the current property value at the resolved offset.
   * @param[in] ubo Destination uniform buffer view.
   */
  void Write(UniformBufferView& ubo) const
  {
    const auto*    data = propertyValue->GetValueAddress();
    const uint32_t rows = MatrixRows();
    if(rows)
    {
      for(uint32_t row = 0u; row < rows; ++row)
      {
        ubo.Write(static_cast<const float*>(data) + row * rows, sizeof(float) * rows, offset + row * matrixStride);
      }
    }
    else
    {
      ubo.Write(data, static_cast<uint32_t>(propertyValue->GetValueSize()), offset);
    }
  }

private:
  /**
   * @brief Determine whether the value needs row-by-row writes.
   * @return Three for a strided mat3, two for a Vector4 used as mat2, or zero for a contiguous write.
   */
  uint32_t MatrixRows() const
  {
    if(matrixStride && matrixStride != uint32_t(-1))
    {
      const auto type = propertyValue->GetType();
      if(type == Property::MATRIX3)
      {
        return 3u;
      }
      if(type == Property::VECTOR4)
      {
        return 2u;
      }
    }
    return 0u;
  }

public:
  const PropertyInputImpl* propertyValue{nullptr};
  uint32_t                 offset{0u};
  uint32_t                 matrixStride{0u};
};
} // namespace DALI_NAMESPACE::Internal::Render

#endif // DALI_INTERNAL_RESOLVED_UNIFORM_H
