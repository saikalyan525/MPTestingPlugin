// Copyright Epic Games, Inc. All Rights Reserved.

#include "MultiplayerSessions.h"
#include "Engine/Engine.h"

DEFINE_LOG_CATEGORY(LogMultiplayerSessions);

#define LOCTEXT_NAMESPACE "FMultiplayerSessionsModule"

void FMultiplayerSessionsModule::StartupModule()
{
	// This code will execute after your module is loaded into memory; the exact timing is specified in the .uplugin file per-module
}

void FMultiplayerSessionsModule::ShutdownModule()
{
	// This function may be called during shutdown to clean up your module.  For modules that support dynamic reloading,
	// we call this function before unloading the module.
}

#undef LOCTEXT_NAMESPACE
	
IMPLEMENT_MODULE(FMultiplayerSessionsModule, MultiplayerSessions)
void MPDebug(const FString& Message, bool bError)
{
    if (bError) { UE_LOG(LogMultiplayerSessions, Error, TEXT("%s"), *Message); }
    else { UE_LOG(LogMultiplayerSessions, Log, TEXT("%s"), *Message); }
    if (GEngine) GEngine->AddOnScreenDebugMessage(-1, 45.f, bError ? FColor::Red : FColor::Green, Message, false);
}
