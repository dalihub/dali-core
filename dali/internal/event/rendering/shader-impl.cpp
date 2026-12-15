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

// CLASS HEADER
#include <dali/internal/event/rendering/shader-impl.h> // Dali::Internal::Shader

// EXTERNAL INCLUDES
#include <algorithm>

// INTERNAL INCLUDES
#include <dali/devel-api/object/type-registry.h>
#include <dali/devel-api/scripting/scripting.h>
#include <dali/integration-api/string-utils.h>
#include <dali/internal/event/common/property-helper.h> // DALI_PROPERTY_TABLE_BEGIN, DALI_PROPERTY, DALI_PROPERTY_TABLE_END
#include <dali/internal/event/common/thread-local-storage.h>
#include <dali/internal/event/effects/shader-factory.h>
#include <dali/internal/event/rendering/uniform-block-impl.h>
#include <dali/internal/render/renderers/render-uniform-block.h>
#include <dali/internal/update/manager/update-manager.h>

using Dali::Integration::ToStdStringView;

namespace DALI_NAMESPACE
{
namespace Internal
{
namespace
{
/**
 *            |name             |type    |writable|animatable|constraint-input|enum for index-checking|
 */
DALI_PROPERTY_TABLE_BEGIN
DALI_PROPERTY("program", MAP, true, false, false, Dali::Shader::Property::PROGRAM)
DALI_PROPERTY_TABLE_END(DEFAULT_ACTOR_PROPERTY_START_INDEX, ShaderDefaultProperties)

Dali::Scripting::StringEnum ShaderHintsTable[] =
  {{"NONE", Dali::Shader::Hint::NONE},
   {"OUTPUT_IS_TRANSPARENT", Dali::Shader::Hint::OUTPUT_IS_TRANSPARENT},
   {"MODIFIES_GEOMETRY", Dali::Shader::Hint::MODIFIES_GEOMETRY},
   {"FILE_CACHE_SUPPORT", Dali::Shader::Hint::FILE_CACHE_SUPPORT}};

const uint32_t ShaderHintsTableSize = static_cast<uint32_t>(sizeof(ShaderHintsTable) / sizeof(ShaderHintsTable[0]));

static constexpr uint32_t    DEFAULT_RENDER_PASS_TAG = 0u;
static constexpr const char* DEFAULT_SHADER_NAME("");

BaseHandle Create()
{
  return Dali::BaseHandle();
}

TypeRegistration mType(typeid(Dali::Shader), typeid(Dali::Handle), Create, ShaderDefaultProperties);

#define TOKEN_STRING(x) (#x)

void AppendString(std::string& to, const std::string& append)
{
  if(to.size())
  {
    to += ",";
  }
  to += append;
}

Property::Value HintString(const Dali::Shader::Hint::Value& hints)
{
  std::string s;

  if(hints == Dali::Shader::Hint::NONE)
  {
    s = "NONE";
  }

  if(hints & Dali::Shader::Hint::OUTPUT_IS_TRANSPARENT)
  {
    AppendString(s, "OUTPUT_IS_TRANSPARENT");
  }

  if(hints & Dali::Shader::Hint::MODIFIES_GEOMETRY)
  {
    AppendString(s, "MODIFIES_GEOMETRY");
  }

  return Property::Value(s.c_str());
}

void GetShaderData(const Property::Map& shaderMap, Dali::String& vertexShader, Dali::String& fragmentShader, uint32_t& renderPassTag, Dali::Shader::Hint::Value& hints, Dali::String& name)
{
  hints         = Dali::Shader::Hint::NONE;
  renderPassTag = DEFAULT_RENDER_PASS_TAG;
  name          = DEFAULT_SHADER_NAME;

  if(const Property::Value* value = shaderMap.Find("vertex"))
  {
    vertexShader = value->Get<Dali::String>();
  }

  if(const Property::Value* value = shaderMap.Find("fragment"))
  {
    fragmentShader = value->Get<Dali::String>();
  }

  if(const Property::Value* value = shaderMap.Find("renderPassTag"))
  {
    renderPassTag = static_cast<uint32_t>(value->Get<int32_t>());
  }

  if(const Property::Value* value = shaderMap.Find("name"))
  {
    name = value->Get<Dali::String>();
  }

  if(const Property::Value* value = shaderMap.Find("hints"))
  {
    int32_t hintInteger = 0;
    if(value->Get(hintInteger))
    {
      hints = static_cast<Dali::Shader::Hint::Value>(hintInteger);
    }
    else
    {
      static_cast<void>( // ignore return
        Scripting::GetEnumerationProperty(*value, ShaderHintsTable, ShaderHintsTableSize, hints));
    }
  }
}

} // unnamed namespace

ShaderPtr Shader::New(Dali::StringView                vertexShader,
                      Dali::StringView                fragmentShader,
                      Dali::Shader::Hint::Value       hints,
                      Dali::StringView                shaderName,
                      std::vector<Dali::UniformBlock> uniformBlocks,
                      bool                            strongConnection)
{
  // create scene object first so it's guaranteed to exist for the event side
  auto                             sceneObject = new SceneGraph::Shader();
  OwnerPointer<SceneGraph::Shader> transferOwnership(sceneObject);
  // pass the pointer to base for message passing
  ShaderPtr shader(new Shader(sceneObject));
  // transfer scene object ownership to update manager
  auto&&                     services      = shader->GetEventThreadServices();
  SceneGraph::UpdateManager& updateManager = services.GetUpdateManager();
  AddShaderMessage(updateManager, transferOwnership);

  services.RegisterObject(shader.Get());
  shader->UpdateShaderData(vertexShader, fragmentShader, DEFAULT_RENDER_PASS_TAG, hints, shaderName);

  // Connect UniformBlock without clean up cache
  for(auto&& uniformBlock : uniformBlocks)
  {
    if(uniformBlock)
    {
      if(!GetImplementation(uniformBlock).ConnectToShader(shader.Get(), strongConnection, false))
      {
        DALI_LOG_ERROR("Duplicate uniform block name in Shader constructor.\n");
      }
    }
  }

  return shader;
}

ShaderPtr Shader::New(Dali::Property::Value shaderMap, std::vector<Dali::UniformBlock> uniformBlocks, bool strongConnection)
{
  // create scene object first so it's guaranteed to exist for the event side
  auto                             sceneObject = new SceneGraph::Shader();
  OwnerPointer<SceneGraph::Shader> transferOwnership(sceneObject);
  // pass the pointer to base for message passing
  ShaderPtr shader(new Shader(sceneObject));
  // transfer scene object ownership to update manager
  auto&&                     services      = shader->GetEventThreadServices();
  SceneGraph::UpdateManager& updateManager = services.GetUpdateManager();
  AddShaderMessage(updateManager, transferOwnership);

  services.RegisterObject(shader.Get());
  shader->SetShaderProperty(shaderMap);

  // Connect UniformBlock without clean up cache
  for(auto&& uniformBlock : uniformBlocks)
  {
    if(uniformBlock)
    {
      if(!GetImplementation(uniformBlock).ConnectToShader(shader.Get(), strongConnection, false))
      {
        DALI_LOG_ERROR("Duplicate uniform block name in Shader constructor.\n");
      }
    }
  }

  return shader;
}

const SceneGraph::Shader& Shader::GetShaderSceneObject() const
{
  return static_cast<const SceneGraph::Shader&>(GetSceneObject());
}

void Shader::SetDefaultProperty(Property::Index index, const Property::Value& propertyValue)
{
  switch(index)
  {
    case Dali::Shader::Property::PROGRAM:
    {
      SetShaderProperty(propertyValue);
      break;
    }
  }
}

Property::Value Shader::GetDefaultProperty(Property::Index index) const
{
  Property::Value value;

  switch(index)
  {
    case Dali::Shader::Property::PROGRAM:
    {
      if(mShaderDataList.size() == 1u)
      {
        Dali::Property::Map map;
        map["vertex"]        = Property::Value(mShaderDataList.front()->GetVertexShader());
        map["fragment"]      = Property::Value(mShaderDataList.front()->GetFragmentShader());
        map["renderPassTag"] = Property::Value(static_cast<int32_t>(mShaderDataList.front()->GetRenderPassTag()));
        map["hints"]         = HintString(mShaderDataList.front()->GetHints());
        map["name"]          = Property::Value(mShaderDataList.front()->GetName().c_str());
        value                = map;
      }
      else
      {
        Dali::Property::Array array;
        for(auto&& shaderData : mShaderDataList)
        {
          if(shaderData)
          {
            Dali::Property::Map map;
            map["vertex"]        = Property::Value(shaderData->GetVertexShader());
            map["fragment"]      = Property::Value(shaderData->GetFragmentShader());
            map["renderPassTag"] = Property::Value(static_cast<int32_t>(shaderData->GetRenderPassTag()));
            map["hints"]         = HintString(shaderData->GetHints());
            map["name"]          = Property::Value(shaderData->GetName().c_str());
            array.PushBack(map);
          }
        }
        value = array;
      }
      break;
    }
  }

  return value;
}

Property::Value Shader::GetDefaultPropertyCurrentValue(Property::Index index) const
{
  return GetDefaultProperty(index); // Event-side only properties
}

Shader::Shader(const SceneGraph::Shader* sceneObject)
: Object(sceneObject),
  mConnectedUniformBlockCount(0u)
{
}

void Shader::UpdateShaderData(Dali::StringView          vertexSource,
                              Dali::StringView          fragmentSource,
                              uint32_t                  renderPassTag,
                              Dali::Shader::Hint::Value hints,
                              Dali::StringView          name)
{
  // Try to load a pre-compiled shader binary for the source pair:
  ThreadLocalStorage&     tls           = ThreadLocalStorage::Get();
  ShaderFactory&          shaderFactory = tls.GetShaderFactory();
  size_t                  shaderHash;
  Internal::ShaderDataPtr shaderData = shaderFactory.Load(ToStdStringView(vertexSource),
                                                          ToStdStringView(fragmentSource),
                                                          hints, renderPassTag,
                                                          ToStdStringView(name), shaderHash);

  std::vector<Internal::ShaderDataPtr>::iterator shaderDataIterator = std::find_if(mShaderDataList.begin(), mShaderDataList.end(), [&shaderData](const Internal::ShaderDataPtr& shaderDataItem)
  { return shaderDataItem->GetRenderPassTag() == shaderData->GetRenderPassTag(); });
  if(shaderDataIterator != mShaderDataList.end())
  {
    *shaderDataIterator = shaderData;
  }
  else
  {
    mShaderDataList.push_back(shaderData);
  }

  // Add shader data to scene-object
  SceneGraph::UpdateShaderDataMessage(GetEventThreadServices(), GetShaderSceneObject(), shaderData);
}

void Shader::SetShaderProperty(const Dali::Property::Value& shaderMap)
{
  if(shaderMap.GetType() == Property::MAP)
  {
    const Dali::Property::Map* map = shaderMap.GetMap();
    if(map)
    {
      Dali::String              vertex;
      Dali::String              fragment;
      uint32_t                  renderPassTag{DEFAULT_RENDER_PASS_TAG};
      Dali::Shader::Hint::Value hints(Dali::Shader::Hint::NONE);
      Dali::String              name(DEFAULT_SHADER_NAME);
      GetShaderData(*map, vertex, fragment, renderPassTag, hints, name);

      UpdateShaderData(vertex, fragment, renderPassTag, hints, name);
    }
  }
  else if(shaderMap.GetType() == Property::ARRAY)
  {
    const Dali::Property::Array* array = shaderMap.GetArray();
    if(array)
    {
      uint32_t arraySize = array->Count();
      for(uint32_t i = 0; i < arraySize; ++i)
      {
        const Dali::Property::Map* map = array->GetElementAt(i).GetMap();
        if(map)
        {
          Dali::String              vertex;
          Dali::String              fragment;
          uint32_t                  renderPassTag{DEFAULT_RENDER_PASS_TAG};
          Dali::Shader::Hint::Value hints(Dali::Shader::Hint::NONE);
          Dali::String              name(DEFAULT_SHADER_NAME);
          GetShaderData(*map, vertex, fragment, renderPassTag, hints, name);

          UpdateShaderData(vertex, fragment, renderPassTag, hints, name);
        }
      }
    }
  }
  else
  {
    DALI_LOG_ERROR("Shader program property should be a map or array of map.\n");
  }
}

bool Shader::HasUniformBlockName(std::string_view name) const
{
  for(const auto* block : mConnectedUniformBlocks)
  {
    if(block->GetUniformBlockName() == name)
    {
      return true;
    }
  }
  return false;
}

void Shader::ConnectUniformBlock(UniformBlock& uniformBlock, bool strongConnection, bool programCacheCleanRequired)
{
  mConnectedUniformBlocks.push_back(&uniformBlock);
  ++mConnectedUniformBlockCount;
  if(strongConnection)
  {
    mStrongConnectedUniformBlockList.push_back(Dali::UniformBlock(&uniformBlock));
  }
  else
  {
    AddObserver(uniformBlock);
  }

  if(DALI_LIKELY(EventThreadServices::IsCoreRunning()))
  {
    auto& eventThreadServices = GetEventThreadServices();

    {
      using LocalType = MessageValue1<SceneGraph::Shader, Render::UniformBlock*>;
      uint32_t* slot  = eventThreadServices.ReserveMessageSlot(sizeof(LocalType));

      new(slot) LocalType(&GetShaderSceneObject(), &SceneGraph::Shader::ConnectUniformBlock, const_cast<Render::UniformBlock*>(&uniformBlock.GetUniformBlockSceneObject()));
    }
    if(programCacheCleanRequired)
    {
      RequestClearProgramCacheMessage(eventThreadServices.GetUpdateManager());
    }
  }
}

void Shader::DisconnectUniformBlock(UniformBlock& uniformBlock)
{
  auto connectedBlock = std::find(mConnectedUniformBlocks.begin(), mConnectedUniformBlocks.end(), &uniformBlock);
  DALI_ASSERT_ALWAYS(connectedBlock != mConnectedUniformBlocks.end());
  mConnectedUniformBlocks.erase(connectedBlock);
  --mConnectedUniformBlockCount;
  RemoveObserver(uniformBlock);
  for(auto iter = mStrongConnectedUniformBlockList.begin(); iter != mStrongConnectedUniformBlockList.end();)
  {
    if((*iter).GetObjectPtr() == &uniformBlock)
    {
      iter = mStrongConnectedUniformBlockList.erase(iter);
    }
    else
    {
      ++iter;
    }
  }

  if(DALI_LIKELY(EventThreadServices::IsCoreRunning()))
  {
    auto& eventThreadServices = GetEventThreadServices();

    {
      using LocalType = MessageValue1<SceneGraph::Shader, Render::UniformBlock*>;
      uint32_t* slot  = eventThreadServices.ReserveMessageSlot(sizeof(LocalType));

      new(slot) LocalType(&GetShaderSceneObject(), &SceneGraph::Shader::DisconnectUniformBlock, const_cast<Render::UniformBlock*>(&uniformBlock.GetUniformBlockSceneObject()));
    }
    RequestClearProgramCacheMessage(eventThreadServices.GetUpdateManager());
  }
}

uint32_t Shader::GetConnectedUniformBlockCount() const
{
  return mConnectedUniformBlockCount;
}

void Shader::ObjectDestroyed(Object& object)
{
  auto* uniformBlock = dynamic_cast<UniformBlock*>(&object);
  if(uniformBlock)
  {
    // Disconnect uniform block connection automatically if UniformBlock is destroyed.
    DisconnectUniformBlock(*uniformBlock);
  }
}

Shader::~Shader()
{
  for(auto& block : mStrongConnectedUniformBlockList)
  {
    GetImplementation(block).ForgetDestroyedShader(this);
  }
  if(DALI_UNLIKELY(!EventThreadServices::IsEventThread()))
  {
    DALI_LOG_ERROR("~Shader[%p] called from non-UI thread! something unknown issue will be happened!\n", this);
  }

  if(DALI_LIKELY(EventThreadServices::IsCoreRunning()))
  {
    EventThreadServices&       eventThreadServices = GetEventThreadServices();
    SceneGraph::UpdateManager& updateManager       = eventThreadServices.GetUpdateManager();

    // TODO : Need to clear cache for strong-connected case.
    // For now, block this code until gltf-conformance.test SIGSEGV fixed.
    // if(DALI_UNLIKELY(!mStrongConnectedUniformBlockList.empty()))
    // {
    //   RequestClearProgramCacheMessage(updateManager);
    // }
    RemoveShaderMessage(updateManager, &GetShaderSceneObject());

    // Remove shader data from factory cache
    for(auto&& shaderData : mShaderDataList)
    {
      if(shaderData)
      {
        ThreadLocalStorage& tls           = ThreadLocalStorage::Get();
        ShaderFactory&      shaderFactory = tls.GetShaderFactory();
        shaderFactory.Remove(*shaderData);
      }
    }

    eventThreadServices.UnregisterObject(this);
  }
}

uint32_t Shader::GetShaderLanguageVersion()
{
  Dali::Internal::ThreadLocalStorage& tls = Dali::Internal::ThreadLocalStorage::Get();
  return tls.GetShaderLanguageVersion();
}

std::string Shader::GetShaderVersionPrefix()
{
  Dali::Internal::ThreadLocalStorage& tls = Dali::Internal::ThreadLocalStorage::Get();
  return tls.GetShaderVersionPrefix();
}

std::string Shader::GetVertexShaderPrefix()
{
  Dali::Internal::ThreadLocalStorage& tls = Dali::Internal::ThreadLocalStorage::Get();
  return GenerateTaggedShaderPrefix(tls.GetVertexShaderPrefix());
}

std::string Shader::GetFragmentShaderPrefix()
{
  Dali::Internal::ThreadLocalStorage& tls = Dali::Internal::ThreadLocalStorage::Get();
  return GenerateTaggedShaderPrefix(tls.GetFragmentShaderPrefix());
}

std::string Shader::GenerateTaggedShaderPrefix(const std::string& shaderPrefix)
{
  // The tag is added at the top of vertex/fragment shader and
  // contains an offset where the source code starts after
  // the prefix.
  // This offset is used later by the graphics backend to ignore
  // the legacy prefix if provided with new versioned shader.
  // When shader contains tagged prefix, then it starts with:
  // "//@legacy-prefix-end <offset>" tag.
  static const std::string TAG           = "//@legacy-prefix-end ";
  const uint32_t           OFFSET_DIGITS = 5; // offset allocates 5 digits

  auto prefix       = std::string(TAG + "00000\n") + shaderPrefix;
  auto prefixLength = prefix.length();
  char tmp          = *(prefix.data() + TAG.length() + OFFSET_DIGITS);
  std::snprintf(prefix.data() + TAG.size(), OFFSET_DIGITS + 1, "%05d", int(prefixLength));
  *(prefix.data() + TAG.length() + OFFSET_DIGITS) = tmp;
  return prefix;
}

} // namespace Internal
} //namespace DALI_NAMESPACE
