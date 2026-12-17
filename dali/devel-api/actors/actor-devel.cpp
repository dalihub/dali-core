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
#include <dali/devel-api/actors/actor-devel.h>
#include <dali/devel-api/actors/actor-enumerations-devel.h>
#include <dali/integration-api/string-utils.h>
#include <dali/internal/event/actors/actor-coords.h>
#include <dali/internal/event/actors/actor-impl.h>
#include <dali/internal/event/actors/actor-language-table.h>

namespace DALI_NAMESPACE
{
namespace DevelActor
{
Actor GetVisiblityChangedActor()
{
  return Dali::Actor(Internal::Actor::GetVisiblityChangedActor().Get());
}

ChildOrderChangedSignalType& ChildOrderChangedSignal(Actor actor)
{
  return GetImplementation(actor).ChildOrderChangedSignal();
}

OnRelayoutSignalType& OnRelayoutSignal(Actor actor)
{
  return GetImplementation(actor).OnRelayoutSignal();
}

void SetNeedGesturePropagation(Actor actor, bool propagation)
{
  return GetImplementation(actor).SetNeedGesturePropagation(propagation);
}

void SwitchParent(Actor actor, Actor newParent)
{
  return GetImplementation(actor).SwitchParent(GetImplementation(newParent));
}

Actor::TouchEventSignalType& HitTestResultSignal(Actor actor)
{
  return GetImplementation(actor).HitTestResultSignal();
}

Matrix GetWorldTransform(Actor actor)
{
  return CalculateActorWorldTransform(GetImplementation(actor));
}

Vector4 GetWorldColorMultiplier(Actor actor)
{
  return CalculateActorWorldColorMultiplier(GetImplementation(actor));
}

void LookAt(Actor actor, Vector3 target, Vector3 up, Vector3 localForward, Vector3 localUp)
{
  auto orientation = CalculateActorLookAtOrientation(GetImplementation(actor), target, up, localForward, localUp);
  GetImplementation(actor).SetOrientation(orientation);
}

bool IsHittable(Actor actor)
{
  return GetImplementation(actor).IsHittable();
}

bool GetTouchRequired(Actor actor)
{
  return GetImplementation(actor).GetTouchRequired();
}

void SetResizePolicy(Actor actor, ResizePolicy::Type policy, Dimension::Type dimension)
{
  return GetImplementation(actor).SetResizePolicy(policy, dimension);
}

ResizePolicy::Type GetResizePolicy(Actor actor, Dimension::Type dimension)
{
  return GetImplementation(actor).GetResizePolicy(dimension);
}

float GetHeightForWidth(Actor actor, float width)
{
  return GetImplementation(actor).GetHeightForWidth(width);
}

float GetWidthForHeight(Actor actor, float height)
{
  return GetImplementation(actor).GetWidthForHeight(height);
}

float GetRelayoutSize(Actor actor, Dimension::Type dimension)
{
  return GetImplementation(actor).GetRelayoutSize(dimension);
}

void SetRelayoutEnabled(Actor actor, bool relayoutEnabled)
{
  GetImplementation(actor).SetRelayoutEnabled(relayoutEnabled);
}

Vector3 GetTargetSize(const Actor& actor)
{
  return GetImplementation(actor).GetTargetSize();
}

Vector3 GetNaturalSize(const Actor& actor)
{
  return GetImplementation(actor).GetNaturalSize();
}

void SetLanguage(Actor actor, StringView language)
{
  Internal::ConstString value;
  value.SetString(language); // An empty language (INHERIT_LANGUAGE) becomes the empty ConstString
  GetImplementation(actor).SetLanguage(value);
}

String GetLanguage(const Actor& actor)
{
  return Integration::ToDaliString(GetImplementation(actor).GetLanguage().GetStringView());
}

String GetEffectiveLanguage(const Actor& actor)
{
  return Integration::ToDaliString(GetImplementation(actor).GetEffectiveLanguage().GetStringView());
}

LanguageChangedSignalType& LanguageChangedSignal(Actor actor)
{
  return GetImplementation(actor).LanguageChangedSignal();
}

StringView GetInheritedLanguage(const Actor& actor)
{
  const auto&                         impl  = GetImplementation(actor);
  const Internal::ActorLanguageTable* table = Internal::ActorLanguageTable::Get();
  return table ? Integration::ToDaliStringView(table->GetInheritedLanguage(impl).GetStringView()) : StringView();
}

void Add(Actor actor, Actor child)
{
  GetImplementation(actor).Add(GetImplementation(child));
}

} // namespace DevelActor

} //namespace DALI_NAMESPACE
