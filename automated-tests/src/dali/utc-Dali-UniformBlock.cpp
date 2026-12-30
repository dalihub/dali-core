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

#include <dali-test-suite-utils.h>
#include <dali/devel-api/actors/actor-devel.h>
#include <dali/devel-api/actors/actor-enumerations-devel.h>
#include <dali/devel-api/threading/thread.h>
#include <dali/integration-api/shader-integ.h>
#include <dali/integration-api/string-utils.h>
#include <dali/internal/event/rendering/uniform-block-impl.h>
#include <dali/public-api/dali-core.h>
#include <mesh-builder.h>
#include <stdlib.h>

#include <iostream>

#include <test-platform-abstraction.h>

using namespace Dali;
using Dali::Integration::ToDaliString;
using Dali::Integration::ToDaliStringView;

void utc_dali_uniform_block_startup(void)
{
  test_return_value = TET_UNDEF;
}

void utc_dali_uniform_block_cleanup(void)
{
  test_return_value = TET_PASS;
}

namespace
{
static const char* VertexSource =
  "This is a custom vertex shader\n"
  "made on purpose to look nothing like a normal vertex shader inside dali\n";

static const char* FragmentSource =
  "This is a custom fragment shader\n"
  "made on purpose to look nothing like a normal fragment shader inside dali\n";

void TestConstraintNoBlue(Vector4& current, const PropertyInputContainer& inputs)
{
  current.b = 0.0f;
}

} // namespace

int UtcDaliUniformBlockMethodNewP1(void)
{
  TestApplication application;

  UniformBlock uniformBlock = UniformBlock::New("testBlock");
  DALI_TEST_EQUALS((bool)uniformBlock, true, TEST_LOCATION);
  END_TEST;
}

int UtcDaliUniformBlockMethodNewN1(void)
{
  TestApplication application;

  UniformBlock uniformBlock;
  DALI_TEST_EQUALS((bool)uniformBlock, false, TEST_LOCATION);
  END_TEST;
}

int UtcDaliUniformBlockAssignmentOperator(void)
{
  TestApplication application;

  UniformBlock uniformBlock1 = UniformBlock::New("testBlock");

  UniformBlock uniformBlock2;

  DALI_TEST_CHECK(!(uniformBlock1 == uniformBlock2));

  uniformBlock2 = uniformBlock1;

  DALI_TEST_CHECK(uniformBlock1 == uniformBlock2);

  uniformBlock2 = UniformBlock::New("testBlock");

  DALI_TEST_CHECK(!(uniformBlock1 == uniformBlock2));

  END_TEST;
}

int UtcDaliUniformBlockMoveConstructor(void)
{
  TestApplication application;

  UniformBlock uniformBlock = UniformBlock::New("testBlock");
  DALI_TEST_CHECK(uniformBlock);
  DALI_TEST_EQUALS(1, uniformBlock.GetBaseObject().ReferenceCount(), TEST_LOCATION);

  // Register a custom property
  Vector2         vec(1.0f, 2.0f);
  Property::Index customIndex = uniformBlock.RegisterProperty("custom", vec);
  DALI_TEST_EQUALS(uniformBlock.GetProperty<Vector2>(customIndex), vec, TEST_LOCATION);

  UniformBlock move = std::move(uniformBlock);
  DALI_TEST_CHECK(move);
  DALI_TEST_EQUALS(1, move.GetBaseObject().ReferenceCount(), TEST_LOCATION);
  DALI_TEST_EQUALS(move.GetProperty<Vector2>(customIndex), vec, TEST_LOCATION);
  DALI_TEST_CHECK(!uniformBlock);

  END_TEST;
}

int UtcDaliUniformBlockMoveAssignment(void)
{
  TestApplication application;

  UniformBlock uniformBlock = UniformBlock::New("testBlock");
  DALI_TEST_CHECK(uniformBlock);
  DALI_TEST_EQUALS(1, uniformBlock.GetBaseObject().ReferenceCount(), TEST_LOCATION);

  // Register a custom property
  Vector2         vec(1.0f, 2.0f);
  Property::Index customIndex = uniformBlock.RegisterProperty("custom", vec);
  DALI_TEST_EQUALS(uniformBlock.GetProperty<Vector2>(customIndex), vec, TEST_LOCATION);

  UniformBlock move;
  move = std::move(uniformBlock);
  DALI_TEST_CHECK(move);
  DALI_TEST_EQUALS(1, move.GetBaseObject().ReferenceCount(), TEST_LOCATION);
  DALI_TEST_EQUALS(move.GetProperty<Vector2>(customIndex), vec, TEST_LOCATION);
  DALI_TEST_CHECK(!uniformBlock);

  END_TEST;
}

int UtcDaliUniformBlockDownCast01(void)
{
  TestApplication application;

  UniformBlock uniformBlock1 = UniformBlock::New("testBlock");

  BaseHandle   handle(uniformBlock1);
  UniformBlock uniformBlock2 = UniformBlock::DownCast(handle);
  DALI_TEST_EQUALS((bool)uniformBlock2, true, TEST_LOCATION);
  DALI_TEST_CHECK(uniformBlock1 == uniformBlock2);
  END_TEST;
}

int UtcDaliUniformBlockDownCast02(void)
{
  TestApplication application;

  Handle       handle       = Handle::New(); // Create a custom object
  UniformBlock uniformBlock = UniformBlock::DownCast(handle);
  DALI_TEST_EQUALS((bool)uniformBlock, false, TEST_LOCATION);
  END_TEST;
}

int UtcDaliUniformBlockGetUniformBlockNameP(void)
{
  TestApplication application;

  UniformBlock uniformBlock1 = UniformBlock::New("testBlock");
  UniformBlock uniformBlock2 = UniformBlock::New("testBlock2");

  DALI_TEST_EQUALS(uniformBlock1.GetUniformBlockName().Data(), "testBlock", TEST_LOCATION);
  DALI_TEST_EQUALS(uniformBlock2.GetUniformBlockName().Data(), "testBlock2", TEST_LOCATION);

  UniformBlock move;
  move = std::move(uniformBlock1);
  DALI_TEST_CHECK(move);
  DALI_TEST_EQUALS(move.GetUniformBlockName().Data(), "testBlock", TEST_LOCATION);

  END_TEST;
}

int UtcDaliUniformBlockGetUniformBlockNameN(void)
{
  TestApplication application;

  UniformBlock uniformBlock;
  try
  {
    auto        sv   = uniformBlock.GetUniformBlockName();
    std::string name = std::string(sv.Data(), sv.Size());
    DALI_TEST_CHECK(false); // Should not get here
  }
  catch(...)
  {
    DALI_TEST_CHECK(true); // We expect an assert
  }

  END_TEST;
}

int UtcDaliUniformBlockConnectToShader(void)
{
  TestApplication application;

  Shader   shader   = Shader::New(VertexSource, FragmentSource);
  Geometry geometry = CreateQuadGeometry();
  Renderer renderer = Renderer::New(geometry, shader);

  Actor actor = Actor::New();
  actor.AddRenderer(renderer);
  actor.SetProperty(Actor::Property::SIZE, Vector2(400.0f, 400.0f));
  application.GetScene().Add(actor);

  UniformBlock uniformBlock = UniformBlock::New("testBlock");

  tet_printf("Connect to shader\n");
  bool ret = uniformBlock.ConnectToShader(shader);
  DALI_TEST_EQUALS(ret, true, TEST_LOCATION);

  tet_printf("Re-connect to already connected uniform block will be failed\n");
  ret = uniformBlock.ConnectToShader(shader);
  DALI_TEST_EQUALS(ret, false, TEST_LOCATION);

  Shader shader2 = Shader::New(VertexSource, FragmentSource);
  tet_printf("Connect to new shader with same source code.\n");
  ret = uniformBlock.ConnectToShader(shader2);
  DALI_TEST_EQUALS(ret, true, TEST_LOCATION);

  tet_printf("connect empty shader handle will be failed\n");
  ret = uniformBlock.ConnectToShader(Dali::Shader());
  DALI_TEST_EQUALS(ret, false, TEST_LOCATION);

  tet_printf("disconnect from shader\n");
  uniformBlock.DisconnectFromShader(shader);
  uniformBlock.DisconnectFromShader(Dali::Shader());

  tet_printf("Connect to shader\n");
  ret = uniformBlock.ConnectToShader(shader);
  DALI_TEST_EQUALS(ret, true, TEST_LOCATION);

  application.SendNotification();
  application.Render(0);

  shader2.Reset();

  application.SendNotification();
  application.Render(0);

  END_TEST;
}

int UtcDaliUniformBlockDuplicateName(void)
{
  TestApplication application;
  auto&           graphics = application.GetGraphicsController();
  graphics.AddCustomUniformBlock(TestGraphicsReflection::TestUniformBlockInfo{
    "sharedBlock", 0, 0, 16u, {{"uValue", Graphics::UniformClass::UNIFORM, 0, 0, {0u}, {1u}, 0, Property::Type::FLOAT, 16u, 0}}});
  Shader       shader   = Shader::New(VertexSource, FragmentSource);
  Geometry     geometry = CreateQuadGeometry();
  Renderer     renderer = Renderer::New(geometry, shader);
  UniformBlock first    = UniformBlock::New("sharedBlock");
  UniformBlock second   = UniformBlock::New("sharedBlock");
  Actor        actor    = Actor::New();
  actor.SetProperty(Actor::Property::SIZE, Vector2(100.0f, 100.0f));
  actor.AddRenderer(renderer);
  application.GetScene().Add(actor);
  first.RegisterProperty("uValue", 7.0f);

  DALI_TEST_EQUALS(first.ConnectToShader(shader), true, TEST_LOCATION);
  DALI_TEST_EQUALS(second.ConnectToShader(shader), false, TEST_LOCATION);
  second.Reset();
  application.SendNotification();
  application.Render(0);
  DALI_TEST_CHECK(graphics.mLastUniformBinding.buffer != nullptr);
  const auto* values = reinterpret_cast<const float*>(graphics.mLastUniformBinding.buffer->memory.data() + graphics.mLastUniformBinding.offset);
  DALI_TEST_EQUALS(values[0], 7.0f, TEST_LOCATION);

  DALI_TEST_EQUALS(first.ConnectToShader(shader), false, TEST_LOCATION);
  first.DisconnectFromShader(shader);
  second = UniformBlock::New("sharedBlock");
  DALI_TEST_EQUALS(second.ConnectToShader(shader), true, TEST_LOCATION);
  DALI_TEST_EQUALS(first.ConnectToShader(Shader::New(VertexSource, FragmentSource)), true, TEST_LOCATION);
  END_TEST;
}

int UtcDaliUniformBlockStrongShaderDestruction(void)
{
  TestApplication application;
  UniformBlock    block  = UniformBlock::New("sharedBlock");
  Shader          first  = Shader::New(VertexSource, FragmentSource);
  Shader          second = Shader::New(FragmentSource, VertexSource);

  DALI_TEST_EQUALS(block.ConnectToShader(first, true), true, TEST_LOCATION);
  DALI_TEST_EQUALS(block.ConnectToShader(second, true), true, TEST_LOCATION);
  DALI_TEST_EQUALS(GetImplementation(block).GetConnectedShaderCount(), 2u, TEST_LOCATION);
  first.Reset();
  DALI_TEST_EQUALS(GetImplementation(block).GetConnectedShaderCount(), 1u, TEST_LOCATION);

  Shader third = Shader::New(VertexSource, VertexSource);
  DALI_TEST_EQUALS(block.ConnectToShader(third, true), true, TEST_LOCATION);
  DALI_TEST_EQUALS(GetImplementation(block).GetConnectedShaderCount(), 2u, TEST_LOCATION);
  END_TEST;
}

int UtcDaliUniformBlockConstructorDuplicateName(void)
{
  TestApplication application;
  UniformBlock    first  = UniformBlock::New("sharedBlock");
  UniformBlock    second = UniformBlock::New("sharedBlock");

  Shader sourceShader = Integration::ShaderNewWithUniformBlock(VertexSource, FragmentSource, Shader::Hint::NONE, "duplicate-block", {first, second});
  DALI_TEST_EQUALS(second.ConnectToShader(sourceShader), false, TEST_LOCATION);
  first.DisconnectFromShader(sourceShader);
  DALI_TEST_EQUALS(second.ConnectToShader(sourceShader), true, TEST_LOCATION);

  Property::Map shaderMap;
  shaderMap["vertex"]   = VertexSource;
  shaderMap["fragment"] = FragmentSource;
  Shader mapShader      = Integration::ShaderNewWithUniformBlock(shaderMap, {first, second});
  DALI_TEST_EQUALS(second.ConnectToShader(mapShader), false, TEST_LOCATION);
  first.DisconnectFromShader(mapShader);
  DALI_TEST_EQUALS(second.ConnectToShader(mapShader), true, TEST_LOCATION);
  END_TEST;
}

int UtcDaliUniformBlockRejectForeignAndOversizedProperties(void)
{
  TestApplication application;
  auto&           graphics = application.GetGraphicsController();
  application.GetGlAbstraction().SetUniformBufferOffsetAlignment(512u);

  graphics.AddCustomUniformBlock(TestGraphicsReflection::TestUniformBlockInfo{
    "Camera", 0, 0, 32u, {{"uCamera", Graphics::UniformClass::UNIFORM, 0, 0, {16u}, {1u}, 0, Property::Type::FLOAT, 16u, 0}}});
  graphics.AddCustomUniformBlock(TestGraphicsReflection::TestUniformBlockInfo{
    "Material", 0, 0, 32u, {{"uMaterial", Graphics::UniformClass::UNIFORM, 0, 0, {0u}, {1u}, 0, Property::Type::FLOAT, 16u, 0}, {"uSmall", Graphics::UniformClass::UNIFORM, 0, 0, {28u}, {2u}, 0, Property::Type::FLOAT, 16u, 0}}});

  Shader   shader   = Shader::New(VertexSource, FragmentSource);
  Geometry geometry = CreateQuadGeometry();
  Renderer renderer = Renderer::New(geometry, shader);
  Actor    actor    = Actor::New();
  actor.SetProperty(Actor::Property::SIZE, Vector2(100.0f, 100.0f));
  actor.AddRenderer(renderer);
  application.GetScene().Add(actor);

  UniformBlock material = UniformBlock::New("Material");
  DALI_TEST_EQUALS(material.ConnectToShader(shader), true, TEST_LOCATION);
  material.RegisterProperty("uMaterial", 7.0f);
  material.RegisterProperty("uCamera", 19.0f);
  material.RegisterProperty("uSmall", Vector4(1.0f, 2.0f, 3.0f, 4.0f));

  application.SendNotification();
  application.Render(0);
  DALI_TEST_CHECK(graphics.mLastUniformBinding.buffer != nullptr);
  const auto* data   = graphics.mLastUniformBinding.buffer->memory.data() + graphics.mLastUniformBinding.offset;
  const auto* values = reinterpret_cast<const float*>(data);
  DALI_TEST_EQUALS(values[0], 7.0f, TEST_LOCATION);
  DALI_TEST_EQUALS(values[4], 0.0f, TEST_LOCATION);
  END_TEST;
}

namespace
{
// Exercise shared view allocation with both program registration orders.
int TestUniformBlockDifferentProgramSizes(bool smallFirst)
{
  TestApplication application;
  auto&           graphics = application.GetGraphicsController();
  application.GetGlAbstraction().SetUniformBufferOffsetAlignment(512u);
  const uint32_t firstSize  = smallFirst ? 16u : 1024u;
  const uint32_t secondSize = smallFirst ? 1024u : 16u;

  graphics.AddCustomUniformBlock(TestGraphicsReflection::TestUniformBlockInfo{
    "Shared", 0, 0, firstSize, {{"uValue", Graphics::UniformClass::UNIFORM, 0, 0, {0u}, {1u}, 0, Property::Type::FLOAT, 16u, 0}}});

  UniformBlock block = UniformBlock::New("Shared");
  block.RegisterProperty("uValue", 4.0f);

  Shader first = Shader::New(VertexSource, FragmentSource);
  DALI_TEST_EQUALS(block.ConnectToShader(first), true, TEST_LOCATION);
  Shader second = Shader::New(FragmentSource, VertexSource);
  DALI_TEST_EQUALS(block.ConnectToShader(second), true, TEST_LOCATION);
  Geometry firstGeometry = CreateQuadGeometry();
  Renderer firstRenderer = Renderer::New(firstGeometry, first);
  Actor    firstActor    = Actor::New();
  firstActor.SetProperty(Actor::Property::SIZE, Vector2(100.0f, 100.0f));
  firstActor.AddRenderer(firstRenderer);
  application.GetScene().Add(firstActor);
  application.SendNotification();
  application.Render(0);

  // The first program retains its original reflection when the second is created.
  graphics.mCustomUniformBlocks[0].size = secondSize;
  Geometry secondGeometry               = CreateQuadGeometry();
  Renderer secondRenderer               = Renderer::New(secondGeometry, second);
  Actor    secondActor                  = Actor::New();
  secondActor.SetProperty(Actor::Property::SIZE, Vector2(100.0f, 100.0f));
  secondActor.AddRenderer(secondRenderer);
  application.GetScene().Add(secondActor);

  application.SendNotification();
  application.Render(0);
  DALI_TEST_CHECK(graphics.mLastUniformBinding.buffer != nullptr);
  // Both views must fit in the frame allocation, even though their mapped property is identical.
  DALI_TEST_CHECK(graphics.mLastUniformBinding.buffer->memory.size() >= 1536u);
  END_TEST;
}
} // namespace

int UtcDaliUniformBlockSmallThenLargeProgram(void)
{
  return TestUniformBlockDifferentProgramSizes(true);
}

int UtcDaliUniformBlockLargeThenSmallProgram(void)
{
  return TestUniformBlockDifferentProgramSizes(false);
}

int UtcDaliUniformBlockConnectToShaderStrong(void)
{
  TestApplication application;

  Shader   shader   = Shader::New(VertexSource, FragmentSource);
  Geometry geometry = CreateQuadGeometry();
  Renderer renderer = Renderer::New(geometry, shader);

  Actor actor = Actor::New();
  actor.AddRenderer(renderer);
  actor.SetProperty(Actor::Property::SIZE, Vector2(400.0f, 400.0f));
  application.GetScene().Add(actor);

  UniformBlock uniformBlock1 = UniformBlock::New("testBlock1");
  UniformBlock uniformBlock2 = UniformBlock::New("testBlock2");

  tet_printf("Connect to shader as strong\n");
  bool ret = uniformBlock1.ConnectToShader(shader, true);
  DALI_TEST_EQUALS(ret, true, TEST_LOCATION);

  tet_printf("Re-connect to already connected uniform block will be failed\n");
  ret = uniformBlock1.ConnectToShader(shader);
  DALI_TEST_EQUALS(ret, false, TEST_LOCATION);

  tet_printf("Connect to shader as strong\n");
  ret = uniformBlock2.ConnectToShader(shader, true);
  DALI_TEST_EQUALS(ret, true, TEST_LOCATION);

  tet_printf("Re-connect to already connected uniform block will be failed\n");
  ret = uniformBlock2.ConnectToShader(shader, false);
  DALI_TEST_EQUALS(ret, false, TEST_LOCATION);

  tet_printf("Disconnect and then Re-connect as weak\n");
  uniformBlock2.DisconnectFromShader(shader);
  ret = uniformBlock2.ConnectToShader(shader, false);
  DALI_TEST_EQUALS(ret, true, TEST_LOCATION);

  struct TestObjectDestroyedCallback
  {
    TestObjectDestroyedCallback(bool& signalReceived, const Dali::RefObject*& objectPointer)
    : mSignalVerified(signalReceived),
      mObjectPointer(objectPointer)
    {
    }
    void operator()(const Dali::RefObject* objectPointer)
    {
      tet_infoline("Verifying TestObjectDestroyedCallback()");
      if(objectPointer == mObjectPointer)
      {
        mSignalVerified = true;
      }
    }
    bool&                   mSignalVerified;
    const Dali::RefObject*& mObjectPointer;
  };
  // Test whether ubo2 is destroyed and ubo1 is alive
  const Dali::RefObject* ubo1Impl      = uniformBlock1.GetObjectPtr();
  const Dali::RefObject* ubo2Impl      = uniformBlock2.GetObjectPtr();
  bool                   ubo1Destroyed = false;
  bool                   ubo2Destroyed = false;
  ObjectRegistry         registry      = application.GetCore().GetObjectRegistry();
  DALI_TEST_CHECK(registry);
  registry.ObjectDestroyedSignal().Connect(&application, TestObjectDestroyedCallback(ubo1Destroyed, ubo1Impl));
  registry.ObjectDestroyedSignal().Connect(&application, TestObjectDestroyedCallback(ubo2Destroyed, ubo2Impl));

  DALI_TEST_EQUALS(ubo1Destroyed, false, TEST_LOCATION);
  DALI_TEST_EQUALS(ubo2Destroyed, false, TEST_LOCATION);

  uniformBlock1.Reset();
  uniformBlock2.Reset();
  application.SendNotification();
  application.Render();
  application.SendNotification();
  application.Render();

  // Now ubo2 is destroyed, but ubo1 still alive.
  DALI_TEST_EQUALS(ubo1Destroyed, false, TEST_LOCATION);
  DALI_TEST_EQUALS(ubo2Destroyed, true, TEST_LOCATION);

  END_TEST;
}

int UtcDaliUniformBlockGetPropertyFromGraphics01(void)
{
  TestApplication application;

  const std::string uniformBlockName("testBlock");
  const std::string uniformValue1Name("uValue1");
  const std::string uniformValue2Name("uValue2");

  // Values for actor
  const float   value1ForActor = 1.0f;
  const Vector2 value2ForActor(-2.0f, -3.0f);

  // Values for UniformBlock
  const float   value1ForUniformBlock = 10.0f;
  const Vector2 value2ForUniformBlock(20.0f, 30.0f);

  const uint32_t uniformAlign     = sizeof(float) * 4;
  const uint32_t uniformBlockSize = (uniformAlign) * 2;

  tet_infoline("Prepare graphics to check UTC for testBlock\n");
  auto& graphics = application.GetGraphicsController();
  auto& gl       = application.GetGlAbstraction();
  gl.mBufferTrace.EnableLogging(true);

  const uint32_t UNIFORM_BLOCK_ALIGNMENT(512);
  gl.SetUniformBufferOffsetAlignment(UNIFORM_BLOCK_ALIGNMENT);

  // Add custom uniform block
  TestGraphicsReflection::TestUniformBlockInfo block{
    uniformBlockName,
    0,
    0,
    uniformBlockSize,
    {
      {uniformValue1Name, Graphics::UniformClass::UNIFORM, 0, 0, {0}, {1}, 0, Property::Type::FLOAT, uniformAlign, 0},
      {uniformValue2Name, Graphics::UniformClass::UNIFORM, 0, 0, {uniformAlign}, {2}, 0, Property::Type::VECTOR2, uniformAlign, 0},
    }};
  graphics.AddCustomUniformBlock(block);
  tet_infoline("Prepare done\n");

  Shader   shader   = Shader::New(VertexSource, FragmentSource);
  Geometry geometry = CreateQuadGeometry();
  Renderer renderer = Renderer::New(geometry, shader);

  Actor actor = Actor::New();
  actor.AddRenderer(renderer);
  actor.SetProperty(Actor::Property::SIZE, Vector2(400.0f, 400.0f));
  application.GetScene().Add(actor);

  // Register a custom property
  actor.RegisterProperty(ToDaliString(uniformValue1Name), value1ForActor);
  actor.RegisterProperty(ToDaliString(uniformValue2Name), value2ForActor);

  UniformBlock uniformBlock = UniformBlock::New("testBlock");
  DALI_TEST_CHECK(uniformBlock);
  DALI_TEST_EQUALS(uniformBlock.ConnectToShader(shader), true, TEST_LOCATION);

  // Register a custom property
  uniformBlock.RegisterProperty(ToDaliString(uniformValue1Name), value1ForUniformBlock);
  uniformBlock.RegisterProperty(ToDaliString(uniformValue2Name), value2ForUniformBlock);

  // TODO : For now, we should connect to shader before first rendering.
  // We should resolve this bug in future.

  TraceCallStack& graphicsTrace = graphics.mCallStack;
  TraceCallStack& cmdTrace      = graphics.mCommandBufferCallStack;
  graphicsTrace.EnableLogging(true);
  cmdTrace.EnableLogging(true);

  application.SendNotification();
  application.Render(0);

  DALI_TEST_EQUALS(cmdTrace.CountMethod("BindUniformBuffers"), 1, TEST_LOCATION);
  DALI_TEST_CHECK(graphics.mLastUniformBinding.buffer != nullptr);
  DALI_TEST_CHECK(graphics.mLastUniformBinding.emulated == false);

  auto TestRawBuffer = [&](const float expectValue1, const Vector2& expectValue2)
  {
    DALI_TEST_CHECK(graphics.mLastUniformBinding.buffer != nullptr);
    DALI_TEST_CHECK(graphics.mLastUniformBinding.emulated == false);

    tet_printf("Expect value : %f, %fx%f\n", expectValue1, expectValue2.x, expectValue2.y);

    auto data = graphics.mLastUniformBinding.buffer->memory.data();
    data += graphics.mLastUniformBinding.offset;
    const float* fdata = reinterpret_cast<const float*>(data);
    for(uint32_t i = 0u; i < uniformBlockSize / sizeof(float); i++)
    {
      tet_printf("%f ", fdata[i]);
    }
    tet_printf("\n");

    DALI_TEST_EQUALS(fdata[0], expectValue1, TEST_LOCATION);
    DALI_TEST_EQUALS(fdata[(uniformAlign / sizeof(float))], expectValue2.x, TEST_LOCATION);
    DALI_TEST_EQUALS(fdata[(uniformAlign / sizeof(float)) + 1], expectValue2.y, TEST_LOCATION);
  };

  // Test the value
  {
    tet_printf("The result after connected!\n");
    TestRawBuffer(value1ForUniformBlock, value2ForUniformBlock);
  }

  uniformBlock.DisconnectFromShader(shader);

  application.SendNotification();
  application.Render(0);

  // Test the value
  {
    tet_printf("The result after disconnected!\n");
    TestRawBuffer(value1ForActor, value2ForActor);
  }

  uniformBlock.ConnectToShader(shader);

  application.SendNotification();
  application.Render(0);

  // Test the value
  {
    tet_printf("The result after connected again\n");
    TestRawBuffer(value1ForUniformBlock, value2ForUniformBlock);
  }
  actor.RegisterProperty(ToDaliString(uniformValue1Name), value1ForActor * 3.0f);
  actor.RegisterProperty(ToDaliString(uniformValue2Name), value2ForActor * 3.0f);

  application.SendNotification();
  application.Render(0);

  // Test the value
  {
    tet_printf("The result when we change actor property\n");
    TestRawBuffer(value1ForUniformBlock, value2ForUniformBlock);
  }

  uniformBlock.DisconnectFromShader(shader);

  application.SendNotification();
  application.Render(0);

  // Test the value
  {
    tet_printf("The result after disconnected after change actor property\n");
    TestRawBuffer(value1ForActor * 3.0f, value2ForActor * 3.0f);
  }

  uniformBlock.ConnectToShader(shader);

  application.SendNotification();
  application.Render(0);

  // Test the value
  {
    tet_printf("The result after connected again\n");
    TestRawBuffer(value1ForUniformBlock, value2ForUniformBlock);
  }

  uniformBlock.Reset();

  application.SendNotification();
  application.Render(0);

  // Test the value
  {
    tet_printf("Destroy uniform block without disconnect shader. It will disconnect from shader automatically\n");
    TestRawBuffer(value1ForActor * 3.0f, value2ForActor * 3.0f);
  }

  END_TEST;
}

int UtcDaliUniformBlockGetPropertyFromGraphics02(void)
{
  TestApplication application;

  const std::string uniformBlockName("testBlock");
  const std::string uniformValue1Name("uValue1");
  const std::string uniformValue2Name("uValue2");

  // Values for actor
  const float   value1ForActor1 = 1.0f;
  const Vector2 value2ForActor1(-2.0f, -3.0f);
  const float   value1ForActor2 = 3.0f;
  const Vector2 value2ForActor2(-4.0f, -5.0f);

  // Values for UniformBlock
  const float   value1ForUniformBlock = 10.0f;
  const Vector2 value2ForUniformBlock(20.0f, 30.0f);

  const uint32_t uniformAlign     = sizeof(float) * 4;
  const uint32_t uniformBlockSize = (uniformAlign) * 2;

  tet_infoline("Prepare graphics to check UTC for testBlock\n");
  auto& graphics = application.GetGraphicsController();
  auto& gl       = application.GetGlAbstraction();
  gl.mBufferTrace.EnableLogging(true);

  const uint32_t UNIFORM_BLOCK_ALIGNMENT(512);
  gl.SetUniformBufferOffsetAlignment(UNIFORM_BLOCK_ALIGNMENT);

  // Add custom uniform block
  TestGraphicsReflection::TestUniformBlockInfo block{
    uniformBlockName,
    0,
    0,
    uniformBlockSize,
    {
      {uniformValue1Name, Graphics::UniformClass::UNIFORM, 0, 0, {0}, {1}, 0, Property::Type::FLOAT, uniformAlign, 0},
      {uniformValue2Name, Graphics::UniformClass::UNIFORM, 0, 0, {uniformAlign}, {2}, 0, Property::Type::VECTOR2, uniformAlign, 0},
    }};
  graphics.AddCustomUniformBlock(block);
  tet_infoline("Prepare done\n");

  // Create actor1
  Shader   shader1   = Shader::New(VertexSource, FragmentSource);
  Geometry geometry1 = CreateQuadGeometry();
  Renderer renderer1 = Renderer::New(geometry1, shader1);

  Actor actor1 = Actor::New();
  actor1.AddRenderer(renderer1);
  actor1.SetProperty(Actor::Property::SIZE, Vector2(400.0f, 400.0f));
  application.GetScene().Add(actor1);

  // Register a custom property
  actor1.RegisterProperty(ToDaliString(uniformValue1Name), value1ForActor1);
  actor1.RegisterProperty(ToDaliString(uniformValue2Name), value2ForActor1);

  // Create actor2
  Shader   shader2   = Shader::New(FragmentSource, VertexSource);
  Geometry geometry2 = CreateQuadGeometry();
  Renderer renderer2 = Renderer::New(geometry2, shader2);

  Actor actor2 = Actor::New();
  actor2.AddRenderer(renderer2);
  actor2.SetProperty(Actor::Property::SIZE, Vector2(300.0f, 300.0f));
  application.GetScene().Add(actor2);

  // Register a custom property
  actor2.RegisterProperty(ToDaliString(uniformValue1Name), value1ForActor2);
  actor2.RegisterProperty(ToDaliString(uniformValue2Name), value2ForActor2);

  // Connect 2 shader.
  UniformBlock uniformBlock = UniformBlock::New("testBlock");
  DALI_TEST_CHECK(uniformBlock);
  DALI_TEST_EQUALS(uniformBlock.ConnectToShader(shader1), true, TEST_LOCATION);
  DALI_TEST_EQUALS(uniformBlock.ConnectToShader(shader2), true, TEST_LOCATION);

  // Register a custom property
  uniformBlock.RegisterProperty(ToDaliString(uniformValue1Name), value1ForUniformBlock);
  uniformBlock.RegisterProperty(ToDaliString(uniformValue2Name), value2ForUniformBlock);

  TraceCallStack& graphicsTrace = graphics.mCallStack;
  TraceCallStack& cmdTrace      = graphics.mCommandBufferCallStack;
  graphicsTrace.EnableLogging(true);
  cmdTrace.EnableLogging(true);

  application.SendNotification();
  application.Render(0);

  DALI_TEST_CHECK(graphics.mLastUniformBinding.buffer != nullptr);
  DALI_TEST_CHECK(graphics.mLastUniformBinding.emulated == false);

  auto TestRawBuffer = [&](const float expectValue1, const Vector2& expectValue2)
  {
    DALI_TEST_CHECK(graphics.mLastUniformBinding.buffer != nullptr);
    DALI_TEST_CHECK(graphics.mLastUniformBinding.emulated == false);

    tet_printf("Expect value : %f, %fx%f\n", expectValue1, expectValue2.x, expectValue2.y);

    auto data = graphics.mLastUniformBinding.buffer->memory.data();
    data += graphics.mLastUniformBinding.offset;
    const float* fdata = reinterpret_cast<const float*>(data);
    for(uint32_t i = 0u; i < uniformBlockSize / sizeof(float); i++)
    {
      tet_printf("%f ", fdata[i]);
    }
    tet_printf("\n");

    DALI_TEST_EQUALS(fdata[0], expectValue1, TEST_LOCATION);
    DALI_TEST_EQUALS(fdata[(uniformAlign / sizeof(float))], expectValue2.x, TEST_LOCATION);
    DALI_TEST_EQUALS(fdata[(uniformAlign / sizeof(float)) + 1], expectValue2.y, TEST_LOCATION);
  };

  // Test the value
  {
    tet_printf("The result after connected!\n");
    TestRawBuffer(value1ForUniformBlock, value2ForUniformBlock);
  }

  uniformBlock.DisconnectFromShader(shader1);

  application.SendNotification();
  application.Render(0);

  // Test the value
  {
    tet_printf("The result after actor1 shader disconnected!\n");
    TestRawBuffer(value1ForUniformBlock, value2ForUniformBlock);
  }

  uniformBlock.DisconnectFromShader(shader2);

  application.SendNotification();
  application.Render(0);

  // Test the value
  {
    tet_printf("The result after disconnected! (Use standalone buffer)\n");
    TestRawBuffer(value1ForActor2, value2ForActor2);
  }

  actor1.RaiseToTop();

  application.SendNotification();
  application.Render(0);

  // Test the value
  {
    tet_printf("The result after actor1 raise up! (Use standalone buffer)\n");
    TestRawBuffer(value1ForActor1, value2ForActor1);
  }

  uniformBlock.ConnectToShader(shader1);

  application.SendNotification();
  application.Render(0);

  // Test the value
  {
    tet_printf("The result after connected shader1 again\n");
    TestRawBuffer(value1ForUniformBlock, value2ForUniformBlock);
  }
  uniformBlock.ConnectToShader(shader1);

  application.SendNotification();
  application.Render(0);

  // Test the value
  {
    tet_printf("The result after connected again\n");
    TestRawBuffer(value1ForUniformBlock, value2ForUniformBlock);
  }
  END_TEST;
}

int UtcDaliUniformBlockGetPropertyFromGraphics03(void)
{
  tet_infoline("Test for same UBO block name with seperated object.\n");

  TestApplication application;

  const std::string uniformBlockName("testBlock");
  const std::string uniformValue1Name("uValue1");
  const std::string uniformValue2Name("uValue2");

  // Values for UniformBlock
  const float   value1ForUniformBlock1 = 10.0f;
  const Vector2 value2ForUniformBlock1(20.0f, 30.0f);
  const float   value1ForUniformBlock2 = 40.0f;
  const Vector2 value2ForUniformBlock2(50.0f, 60.0f);

  const uint32_t uniformAlign     = sizeof(float) * 4;
  const uint32_t uniformBlockSize = (uniformAlign) * 2;

  tet_infoline("Prepare graphics to check UTC for testBlock\n");
  auto& graphics = application.GetGraphicsController();
  auto& gl       = application.GetGlAbstraction();
  gl.mBufferTrace.EnableLogging(true);

  const uint32_t UNIFORM_BLOCK_ALIGNMENT(512);
  gl.SetUniformBufferOffsetAlignment(UNIFORM_BLOCK_ALIGNMENT);

  // Add custom uniform block
  TestGraphicsReflection::TestUniformBlockInfo block{
    uniformBlockName,
    0,
    0,
    uniformBlockSize,
    {
      {uniformValue1Name, Graphics::UniformClass::UNIFORM, 0, 0, {0}, {1}, 0, Property::Type::FLOAT, uniformAlign, 0},
      {uniformValue2Name, Graphics::UniformClass::UNIFORM, 0, 0, {uniformAlign}, {2}, 0, Property::Type::VECTOR2, uniformAlign, 0},
    }};
  graphics.AddCustomUniformBlock(block);
  tet_infoline("Prepare done\n");

  // Create actor1
  Shader   shader1   = Shader::New(VertexSource, FragmentSource);
  Geometry geometry1 = CreateQuadGeometry();
  Renderer renderer1 = Renderer::New(geometry1, shader1);

  Actor actor1 = Actor::New();
  actor1.AddRenderer(renderer1);
  actor1.SetProperty(Actor::Property::SIZE, Vector2(400.0f, 400.0f));
  application.GetScene().Add(actor1);

  // Create actor2
  Shader   shader2   = Shader::New(FragmentSource, VertexSource);
  Geometry geometry2 = CreateQuadGeometry();
  Renderer renderer2 = Renderer::New(geometry2, shader2);

  Actor actor2 = Actor::New();
  actor2.AddRenderer(renderer2);
  actor2.SetProperty(Actor::Property::SIZE, Vector2(300.0f, 300.0f));
  application.GetScene().Add(actor2);

  tet_printf("Create UBO for actor1.\n");
  UniformBlock uniformBlock1 = UniformBlock::New("testBlock");
  DALI_TEST_CHECK(uniformBlock1);
  DALI_TEST_EQUALS(uniformBlock1.ConnectToShader(shader1), true, TEST_LOCATION);

  // Register a custom property
  uniformBlock1.RegisterProperty(ToDaliString(uniformValue1Name), value1ForUniformBlock1);
  uniformBlock1.RegisterProperty(ToDaliString(uniformValue2Name), value2ForUniformBlock1);

  tet_printf("Create UBO for actor2.\n");
  UniformBlock uniformBlock2 = UniformBlock::New("testBlock");
  DALI_TEST_CHECK(uniformBlock2);
  DALI_TEST_EQUALS(uniformBlock2.ConnectToShader(shader2), true, TEST_LOCATION);

  // Register a custom property
  uniformBlock2.RegisterProperty(ToDaliString(uniformValue1Name), value1ForUniformBlock2);
  uniformBlock2.RegisterProperty(ToDaliString(uniformValue2Name), value2ForUniformBlock2);

  TraceCallStack& graphicsTrace = graphics.mCallStack;
  TraceCallStack& cmdTrace      = graphics.mCommandBufferCallStack;
  graphicsTrace.EnableLogging(true);
  cmdTrace.EnableLogging(true);

  application.SendNotification();
  application.Render(0);

  DALI_TEST_CHECK(graphics.mLastUniformBinding.buffer != nullptr);
  DALI_TEST_CHECK(graphics.mLastUniformBinding.emulated == false);

  auto TestRawBuffer = [&](const float expectValue1, const Vector2& expectValue2, const char* location)
  {
    DALI_TEST_CHECK(graphics.mLastUniformBinding.buffer != nullptr);
    DALI_TEST_CHECK(graphics.mLastUniformBinding.emulated == false);

    tet_printf("Expect value : %f, %fx%f\n", expectValue1, expectValue2.x, expectValue2.y);

    bool  found  = false;
    auto& memory = graphics.mLastUniformBinding.buffer->memory;
    auto  data   = memory.data();
    for(uint32_t offset = 0; offset + uniformAlign * 2 <= memory.size(); offset += UNIFORM_BLOCK_ALIGNMENT)
    {
      const float* fdata = reinterpret_cast<const float*>(data + offset);
      tet_printf("[%u] ", offset);
      for(uint32_t i = 0u; i < uniformBlockSize / sizeof(float); i++)
      {
        tet_printf("%f ", fdata[i]);
      }
      tet_printf("\n");

      if(CompareType<float>(fdata[0], expectValue1, 0.01f) &&
         CompareType<float>(fdata[(uniformAlign / sizeof(float))], expectValue2.x, 0.01f) &&
         CompareType<float>(fdata[(uniformAlign / sizeof(float)) + 1], expectValue2.y, 0.01f))
      {
        found = true;
        break;
      }
    }
    DALI_TEST_EQUALS(found, true, location);
  };

  // Test the value
  {
    tet_printf("The result after connected!\n");
    TestRawBuffer(value1ForUniformBlock1, value2ForUniformBlock1, TEST_LOCATION);
    TestRawBuffer(value1ForUniformBlock2, value2ForUniformBlock2, TEST_LOCATION);
  }

  const float   changedValue1ForUniformBlock1 = -value1ForUniformBlock1;
  const Vector2 changedValue2ForUniformBlock1 = -value2ForUniformBlock1;
  uniformBlock1.RegisterProperty(ToDaliString(uniformValue1Name), changedValue1ForUniformBlock1);
  uniformBlock1.RegisterProperty(ToDaliString(uniformValue2Name), changedValue2ForUniformBlock1);

  application.SendNotification();
  application.Render(0);

  // Test the value
  {
    tet_printf("The result after change value!\n");
    TestRawBuffer(changedValue1ForUniformBlock1, changedValue2ForUniformBlock1, TEST_LOCATION);
    TestRawBuffer(value1ForUniformBlock2, value2ForUniformBlock2, TEST_LOCATION);
  }

  uniformBlock1.DisconnectFromShader(shader1);

  application.SendNotification();
  application.Render(0);

  // Test the value
  {
    tet_printf("The result after shader1 disconnected!\n");
    TestRawBuffer(value1ForUniformBlock2, value2ForUniformBlock2, TEST_LOCATION);
  }

  END_TEST;
}

int UtcDaliUniformBlockConstraint01(void)
{
  TestApplication application;

  tet_infoline("Test that a uniform block property can be constrained");

  Shader   shader   = Shader::New(VertexSource, FragmentSource);
  Geometry geometry = CreateQuadGeometry();
  Renderer renderer = Renderer::New(geometry, shader);

  Actor actor = Actor::New();
  actor.AddRenderer(renderer);
  actor.SetProperty(Actor::Property::SIZE, Vector2(400.0f, 400.0f));
  application.GetScene().Add(actor);

  UniformBlock uniformBlock = UniformBlock::New("testBlock");
  uniformBlock.ConnectToShader(shader);

  Vector4         initialColor = Color::WHITE;
  Property::Index colorIndex   = uniformBlock.RegisterProperty("uFadeColor", initialColor);

  application.SendNotification();
  application.Render(0);
  DALI_TEST_EQUALS(uniformBlock.GetProperty<Vector4>(colorIndex), initialColor, TEST_LOCATION);

  // Apply constraint
  Constraint constraint = Constraint::New<Vector4>(uniformBlock, colorIndex, TestConstraintNoBlue);
  constraint.Apply();
  application.SendNotification();
  application.Render(0);

  // Expect no blue component in either buffer - yellow
  DALI_TEST_EQUALS(uniformBlock.GetCurrentProperty<Vector4>(colorIndex), Color::YELLOW, TEST_LOCATION);
  application.Render(0);
  DALI_TEST_EQUALS(uniformBlock.GetCurrentProperty<Vector4>(colorIndex), Color::YELLOW, TEST_LOCATION);

  uniformBlock.RemoveConstraints();
  uniformBlock.SetProperty(colorIndex, Color::WHITE);
  application.SendNotification();
  application.Render(0);
  DALI_TEST_EQUALS(uniformBlock.GetCurrentProperty<Vector4>(colorIndex), Color::WHITE, TEST_LOCATION);

  END_TEST;
}

int UtcDaliUniformBlockAnimatedProperty01(void)
{
  TestApplication application;

  tet_infoline("Test that a uniform block property can be animated");

  UniformBlock uniformBlock = UniformBlock::New("testBlock");

  Vector4         initialColor = Color::WHITE;
  Property::Index colorIndex   = uniformBlock.RegisterProperty("uFadeColor", initialColor);

  application.SendNotification();
  application.Render(0);
  DALI_TEST_EQUALS(uniformBlock.GetProperty<Vector4>(colorIndex), initialColor, TEST_LOCATION);

  Animation animation = Animation::New(1.0f);
  KeyFrames keyFrames = KeyFrames::New();
  keyFrames.Add(0.0f, initialColor);
  keyFrames.Add(1.0f, Color::TRANSPARENT);
  animation.AnimateBetween(Property(uniformBlock, colorIndex), keyFrames);
  animation.Play();

  application.SendNotification();
  application.Render(500);

  DALI_TEST_EQUALS(uniformBlock.GetCurrentProperty<Vector4>(colorIndex), Color::WHITE * 0.5f, TEST_LOCATION);

  application.Render(500);

  DALI_TEST_EQUALS(uniformBlock.GetCurrentProperty<Vector4>(colorIndex), Color::TRANSPARENT, TEST_LOCATION);

  END_TEST;
}

int UtcDaliUniformBlockDestructWorkerThreadN(void)
{
  TestApplication application;
  tet_infoline("UtcDaliUniformBlockDestructWorkerThreadN Test, for line coverage");

  try
  {
    class TestThread : public Thread
    {
    public:
      virtual void Run()
      {
        tet_printf("Run TestThread\n");
        // Destruct at worker thread.
        mUniformBlock.Reset();
      }

      Dali::UniformBlock mUniformBlock;
    };
    TestThread thread;

    Dali::UniformBlock uniformBlock = Dali::UniformBlock::New("testBlock");
    thread.mUniformBlock            = std::move(uniformBlock);
    uniformBlock.Reset();

    thread.Start();

    thread.Join();
  }
  catch(...)
  {
  }

  // Always success
  DALI_TEST_CHECK(true);

  END_TEST;
}

namespace
{
void EnsureDirtyRectIsEmpty(TestApplication& application, const char* location)
{
  BoundsInteger              clippingRect = TestApplication::DEFAULT_SURFACE_RECT;
  std::vector<BoundsInteger> damagedRects;

  // Try render several frames as full surface.
  for(int i = 0; i < 3; i++)
  {
    application.PreRenderWithPartialUpdate(TestApplication::RENDER_FRAME_INTERVAL, nullptr, damagedRects);
    application.RenderWithPartialUpdate(damagedRects, clippingRect);

    DALI_TEST_EQUALS(damagedRects.size(), 0, location);
  }
}
} // namespace

int utcDaliUniformBlockPartialUpdate(void)
{
  TestApplication application(
    TestApplication::DEFAULT_SURFACE_WIDTH,
    TestApplication::DEFAULT_SURFACE_HEIGHT,
    TestApplication::DEFAULT_HORIZONTAL_DPI,
    TestApplication::DEFAULT_VERTICAL_DPI,
    true,
    true);

  tet_infoline("Check the damaged rect when UniformBlock's property changed");

  const TestGlAbstraction::ScissorParams& glScissorParams(application.GetGlAbstraction().GetScissorParams());

  Shader   shader   = Shader::New("VertexSource", "FragmentSource");
  Geometry geometry = CreateQuadGeometry();
  Renderer renderer = Renderer::New(geometry, shader);

  UniformBlock uniformBlock = UniformBlock::New("testBlock");
  uniformBlock.ConnectToShader(shader);

  Vector4         initialColor = Color::WHITE;
  Property::Index colorIndex   = uniformBlock.RegisterProperty("uFadeColor", initialColor);

  Actor actor = Actor::New();
  actor.AddRenderer(renderer);
  actor.SetProperty(Actor::Property::PIVOT, Pivot::TOP_LEFT);
  actor.SetProperty(Actor::Property::POSITION, Vector3(16.0f, 16.0f, 0.0f));
  actor.SetProperty(Actor::Property::SIZE, Vector3(16.0f, 16.0f, 0.0f));
  DevelActor::SetResizePolicy(actor, ResizePolicy::FIXED, Dimension::ALL_DIMENSIONS);
  application.GetScene().Add(actor);

  application.SendNotification();

  std::vector<BoundsInteger> damagedRects;
  BoundsInteger              clippingRect;

  // 1. Actor added, damaged rect is added size of actor
  damagedRects.clear();
  application.PreRenderWithPartialUpdate(TestApplication::RENDER_FRAME_INTERVAL, nullptr, damagedRects);
  DALI_TEST_EQUALS(damagedRects.size(), 1, TEST_LOCATION);

  // Aligned by 16
  clippingRect = BoundsInteger(0, 752, 48, 48); // in screen coordinates

  DirtyRectChecker(damagedRects, {clippingRect}, true, TEST_LOCATION);
  application.RenderWithPartialUpdate(damagedRects, clippingRect);
  DALI_TEST_EQUALS(clippingRect.x, glScissorParams.x, TEST_LOCATION);
  DALI_TEST_EQUALS(clippingRect.y, glScissorParams.y, TEST_LOCATION);
  DALI_TEST_EQUALS(clippingRect.width, glScissorParams.width, TEST_LOCATION);
  DALI_TEST_EQUALS(clippingRect.height, glScissorParams.height, TEST_LOCATION);

  // Check dirty rect empty
  application.SendNotification();
  damagedRects.clear();

  // Ensure the damaged rect is empty
  EnsureDirtyRectIsEmpty(application, TEST_LOCATION);

  // Change uniform block property
  uniformBlock.SetProperty(colorIndex, Color::RED);
  application.SendNotification();

  damagedRects.clear();
  application.PreRenderWithPartialUpdate(TestApplication::RENDER_FRAME_INTERVAL, nullptr, damagedRects);
  DALI_TEST_EQUALS(damagedRects.size(), 1, TEST_LOCATION);

  // Aligned by 16
  clippingRect = BoundsInteger(0, 752, 48, 48); // in screen coordinates

  DirtyRectChecker(damagedRects, {clippingRect}, true, TEST_LOCATION);
  application.RenderWithPartialUpdate(damagedRects, clippingRect);
  damagedRects.clear();

  // Ensure the damaged rect is empty
  EnsureDirtyRectIsEmpty(application, TEST_LOCATION);

  END_TEST;
}

int UtcDaliUniformBlockConnectToShaderConstructorArray(void)
{
  TestApplication application;

  tet_printf("Create shader at least three sperated tag\n");

  const std::string uniformBlockName("testBlock");
  const std::string uniformValue1Name("uValue1");
  const std::string uniformValue2Name("uValue2");

  const uint32_t uniformAlign     = sizeof(float) * 4;
  const uint32_t uniformBlockSize = (uniformAlign) * 2;

  tet_infoline("Prepare graphics to check UTC for testBlock\n");
  auto& graphics = application.GetGraphicsController();
  auto& gl       = application.GetGlAbstraction();
  gl.mBufferTrace.EnableLogging(true);

  const uint32_t UNIFORM_BLOCK_ALIGNMENT(512);
  gl.SetUniformBufferOffsetAlignment(UNIFORM_BLOCK_ALIGNMENT);

  // Add custom uniform block
  TestGraphicsReflection::TestUniformBlockInfo block{
    uniformBlockName,
    0,
    0,
    uniformBlockSize,
    {
      {uniformValue1Name, Graphics::UniformClass::UNIFORM, 0, 0, {0}, {1}, 0, Property::Type::FLOAT, uniformAlign, 0},
      {uniformValue2Name, Graphics::UniformClass::UNIFORM, 0, 0, {uniformAlign}, {2}, 0, Property::Type::VECTOR2, uniformAlign, 0},
    }};
  graphics.AddCustomUniformBlock(block);
  tet_infoline("Prepare done\n");

  Property::Map map[3];
  map[0]["vertex"]        = VertexSource;
  map[0]["fragment"]      = FragmentSource;
  map[0]["renderPassTag"] = 0;
  map[0]["hints"]         = Shader::Hint::Value::NONE;
  map[0]["name"]          = "Test0";

  map[1]["vertex"]        = FragmentSource;
  map[1]["fragment"]      = VertexSource;
  map[1]["renderPassTag"] = 1;
  map[1]["hints"]         = Shader::Hint::Value::NONE;
  map[1]["name"]          = "Test1";

  map[2]["vertex"]        = VertexSource;
  map[2]["fragment"]      = VertexSource;
  map[2]["renderPassTag"] = 2;
  map[2]["hints"]         = Shader::Hint::Value::NONE;
  map[2]["name"]          = "Test2";

  Property::Array array;
  array.PushBack(map[0]);
  array.PushBack(map[1]);
  array.PushBack(map[2]);

  Shader   shader   = Shader::New(array);
  Geometry geometry = CreateQuadGeometry();
  Renderer renderer = Renderer::New(geometry, shader);

  Actor actor = Actor::New();
  actor.AddRenderer(renderer);
  actor.SetProperty(Actor::Property::SIZE, Vector2(400.0f, 400.0f));
  application.GetScene().Add(actor);

  RenderTaskList taskList      = application.GetScene().GetRenderTaskList();
  CameraActor    defaultCamera = taskList.GetTask(0).GetCameraActor();

  // Create render task with tag
  RenderTask task1 = taskList.CreateTask();
  task1.SetRenderPassTag(1);
  task1.SetCameraActor(defaultCamera);
  task1.SetSourceActor(actor);
  task1.SetExclusive(false);

  RenderTask task2 = taskList.CreateTask();
  task2.SetRenderPassTag(2);
  task2.SetCameraActor(defaultCamera);
  task2.SetSourceActor(actor);
  task2.SetExclusive(false);

  UniformBlock uniformBlock1 = UniformBlock::New(ToDaliString(uniformBlockName));
  UniformBlock uniformBlock2 = UniformBlock::New("testBlock2"); ///< dummy

  tet_printf("Connect to shader\n");
  bool ret = uniformBlock1.ConnectToShader(shader);
  DALI_TEST_EQUALS(ret, true, TEST_LOCATION);

  tet_printf("Re-connect to already connected uniform block will be failed\n");
  ret = uniformBlock1.ConnectToShader(shader);
  DALI_TEST_EQUALS(ret, false, TEST_LOCATION);

  ret = uniformBlock2.ConnectToShader(shader);
  DALI_TEST_EQUALS(ret, true, TEST_LOCATION);

  tet_printf("Re-connect to already connected uniform block will be failed\n");
  ret = uniformBlock2.ConnectToShader(shader);
  DALI_TEST_EQUALS(ret, false, TEST_LOCATION);

  tet_printf("disconnect from shader\n");
  uniformBlock1.DisconnectFromShader(shader);

  ret = uniformBlock2.ConnectToShader(shader);
  DALI_TEST_EQUALS(ret, false, TEST_LOCATION);

  tet_printf("Connect to shader again\n");
  ret = uniformBlock1.ConnectToShader(shader);
  DALI_TEST_EQUALS(ret, true, TEST_LOCATION);

  application.SendNotification();
  application.Render(0);

  uniformBlock2.Reset();

  application.SendNotification();
  application.Render(0);

  uniformBlock1.Reset();

  application.SendNotification();
  application.Render(0);

  END_TEST;
}

int UtcDaliUniformBlockDistinctLayoutsWithSameHash(void)
{
  TestApplication application;
  auto&           graphics = application.GetGraphicsController();
  application.GetGlAbstraction().SetUniformBufferOffsetAlignment(512u);

  // On little-endian platforms the first two bytes of the resolved offsets hash identically:
  // 16 * 33 + 132 == 20 * 33 + 0 after adding the 16-byte array stride.
  constexpr uint32_t firstOffset = 0x8400u;
  constexpr uint32_t blockSize   = firstOffset + 32u;
  graphics.AddCustomUniformBlock(TestGraphicsReflection::TestUniformBlockInfo{
    "Shared", 0, 0, blockSize, {{"uValue", Graphics::UniformClass::UNIFORM, 0, 0, {firstOffset}, {1u}, 2u, Property::Type::FLOAT, 16u, 0u}}});
  UniformBlock block  = UniformBlock::New("Shared");
  auto         index  = block.RegisterProperty("uValue[1]", 4.0f);
  Shader       first  = Shader::New(VertexSource, FragmentSource);
  Shader       second = Shader::New(FragmentSource, VertexSource);
  Shader       third  = Shader::New(VertexSource, VertexSource);
  Shader       fourth = Shader::New(FragmentSource, FragmentSource);
  DALI_TEST_CHECK(block.ConnectToShader(first));
  DALI_TEST_CHECK(block.ConnectToShader(second));
  DALI_TEST_CHECK(block.ConnectToShader(third));
  DALI_TEST_CHECK(block.ConnectToShader(fourth));

  Geometry geometry = CreateQuadGeometry();
  Renderer renderer = Renderer::New(geometry, first);
  Actor    actor    = Actor::New();
  actor.SetProperty(Actor::Property::SIZE, Vector2(100.0f, 100.0f));
  actor.AddRenderer(renderer);
  application.GetScene().Add(actor);
  application.SendNotification();
  application.Render(0);

  const auto& binding = graphics.mLastUniformBinding;
  DALI_TEST_CHECK(binding.buffer != nullptr);
  DALI_TEST_CHECK(binding.buffer->memory.size() >= binding.offset + blockSize);
  DALI_TEST_EQUALS(*reinterpret_cast<const float*>(binding.buffer->memory.data() + binding.offset + firstOffset + 16u), 4.0f, TEST_LOCATION);

  auto& member = graphics.mCustomUniformBlocks[0].members[0];
  // After the second layout creates the index, miss with a third layout and reuse the second.
  const auto CheckLayout = [&](Shader& shader, uint32_t offset, uint32_t stride, float value)
  {
    member.offsets[0]    = offset;
    member.elementStride = stride;
    renderer.SetShader(shader);
    block.SetProperty(index, value);
    application.SendNotification();
    application.Render(0);
    return binding.buffer && binding.buffer->memory.size() >= binding.offset + blockSize &&
           *reinterpret_cast<const float*>(binding.buffer->memory.data() + binding.offset + offset + stride) == value;
  };
  DALI_TEST_CHECK(CheckLayout(second, 4u, 16u, 7.0f));
  DALI_TEST_CHECK(CheckLayout(third, 8u, 280u, 9.0f));
  DALI_TEST_CHECK(CheckLayout(fourth, 4u, 16u, 11.0f));
  END_TEST;
}

int UtcDaliUniformBlockDifferentPropertiesAtSameOffset(void)
{
  TestApplication application;
  auto&           graphics = application.GetGraphicsController();
  application.GetGlAbstraction().SetUniformBufferOffsetAlignment(512u);
  graphics.AddCustomUniformBlock(TestGraphicsReflection::TestUniformBlockInfo{
    "Shared", 0, 0, 16u, {{"uFirst", Graphics::UniformClass::UNIFORM, 0, 0, {0u}, {1u}, 0u, Property::Type::FLOAT, 0u, 0u}}});

  UniformBlock block  = UniformBlock::New("Shared");
  Shader       first  = Shader::New(VertexSource, FragmentSource);
  Shader       second = Shader::New(FragmentSource, VertexSource);
  DALI_TEST_CHECK(block.ConnectToShader(first));
  DALI_TEST_CHECK(block.ConnectToShader(second));
  Geometry geometry = CreateQuadGeometry();
  Renderer renderer = Renderer::New(geometry, first);
  Actor    actor    = Actor::New();
  actor.SetProperty(Actor::Property::SIZE, Vector2(100.0f, 100.0f));
  actor.AddRenderer(renderer);
  application.GetScene().Add(actor);

  // Start with no mappings, then invalidate the empty layout.
  application.SendNotification();
  application.Render(0);
  block.RegisterProperty("uFirst", 3.0f);
  block.RegisterProperty("uSecond", 7.0f);
  application.SendNotification();
  application.Render(0);
  const auto& binding = graphics.mLastUniformBinding;
  DALI_TEST_CHECK(binding.buffer && binding.buffer->memory.size() >= binding.offset + 16u);
  DALI_TEST_EQUALS(*reinterpret_cast<const float*>(binding.buffer->memory.data() + binding.offset), 3.0f, TEST_LOCATION);

  // Each program resolves one property at byte zero, but the sources differ.
  graphics.mCustomUniformBlocks[0].members[0].name = "uSecond";
  renderer.SetShader(second);
  application.SendNotification();
  application.Render(0);
  DALI_TEST_CHECK(binding.buffer && binding.buffer->memory.size() >= binding.offset + 16u);
  DALI_TEST_EQUALS(*reinterpret_cast<const float*>(binding.buffer->memory.data() + binding.offset), 7.0f, TEST_LOCATION);
  END_TEST;
}
