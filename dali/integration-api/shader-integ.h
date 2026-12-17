#ifndef DALI_SHADER_INTEG_H
#define DALI_SHADER_INTEG_H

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
#include <string>      // std::string
#include <string_view> // std::string_view

// INTERNAL INCLUDES
#include <dali/devel-api/common/vector-wrapper.h>
#include <dali/public-api/common/dali-string-view.h>
#include <dali/public-api/rendering/shader.h>
#include <dali/public-api/rendering/uniform-block.h>

namespace DALI_NAMESPACE::Integration
{
/**
 * @brief Queries shader source information from the current thread's graphics configuration.
 *
 * These helpers are for graphics integration and legacy shader source preparation.
 * They describe the current graphics configuration, not a particular Shader object
 * or the capabilities of every graphics context. They require an initialized DALi
 * thread-local context and may block until graphics initialization completes.
 * Generated prefixes are implementation details and must not be cached across
 * graphics configurations. Vertex and fragment prefixes include the legacy-prefix
 * tag used by DALi's shader processing.
 *
 * @note Shader creation through Dali::Shader::New does not require calling these
 * helpers when the supplied source already follows the supported DALi shader format.
 * @{
 */
/**
 * @brief Returns the shading language version reported by the current graphics configuration.
 * @SINCE_2_5.47
 * @return The reported shader language version number.
 */
DALI_CORE_API uint32_t GetShaderLanguageVersion();

/**
 * @brief Returns the raw shader language version prefix.
 * @SINCE_2_5.47
 * @return The untagged version prefix.
 */
DALI_CORE_API Dali::String GetShaderVersionPrefix();

/**
 * @brief Returns the tagged legacy vertex shader prefix, including the language version.
 * @SINCE_2_5.47
 * @return The vertex prefix with its legacy-prefix tag.
 */
DALI_CORE_API Dali::String GetVertexShaderPrefix();

/**
 * @brief Returns the tagged legacy fragment shader prefix, including the language version.
 * @SINCE_2_5.47
 * @return The fragment prefix with its legacy-prefix tag.
 */
DALI_CORE_API Dali::String GetFragmentShaderPrefix();

/** @} */

/**
 * @brief Creates Shader and connect by given uniform blocks
 *
 * @SINCE_2_4.14
 * @param[in] vertexShader Vertex shader code for the effect.
 * @param[in] fragmentShader Fragment Shader code for the effect.
 * @param[in] hints Hints to define the geometry of the rendered object
 * @param[in] shaderName The name of this shader.
 * @param[in] uniformBlocks Uniform blocks to be connected to shader.
 * @param[in] strongConnection Whether the shader retains the blocks. With the default weak connection, the caller must retain them. Only one block of each name can connect to a shader.
 * @return A handle to a shader effect
 */
DALI_CORE_API Dali::Shader ShaderNewWithUniformBlock(Dali::StringView vertexShader, Dali::StringView fragmentShader, Shader::Hint::Value hints, Dali::StringView shaderName, std::vector<Dali::UniformBlock> uniformBlocks, bool strongConnection = false);

/**
 * @brief Creates Shader and connect by given uniform blocks
 *
 * @SINCE_2_4.31
 * @param[in] shaderMap Property::Map of shader data or Property::Array of Property::Map.
 * Property::Map format is {"renderPassTag":"", "vertex":"", "fragment":"", "hints":""}
 * shaderMap can be Property::Array of Property::Map for multi pass shading.
 * @param[in] uniformBlocks Uniform blocks to be connected to shader.
 * @param[in] strongConnection Whether the shader retains the blocks. With the default weak connection, the caller must retain them. Only one block of each name can connect to a shader.
 * @return A handle to a shader effect
 */
DALI_CORE_API Dali::Shader ShaderNewWithUniformBlock(Dali::Property::Value shaderMap, std::vector<Dali::UniformBlock> uniformBlocks, bool strongConnection = false);

/**
 * @brief Generates tag 'legacy-prefix-end' with end position of
 * prefix text to make shader code parsing easier.
 *
 * @SINCE_2_3.43
 * @return Generated string with tag.
 */
DALI_CORE_API std::string GenerateTaggedShaderPrefix(const std::string& shaderPrefix);

} //namespace DALI_NAMESPACE::Integration

#endif // DALI_SHADER_INTEG_H
