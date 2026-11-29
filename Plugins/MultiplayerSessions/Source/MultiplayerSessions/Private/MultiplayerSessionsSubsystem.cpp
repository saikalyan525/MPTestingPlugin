// Fill out your copyright notice in the Description page of Project Settings.


#include "MultiplayerSessionsSubsystem.h"
#include "OnlineSubsystem.h"
#include "OnlineSubsystemUtils.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Engine/NetDriver.h"
#include "MultiplayerSessions.h"
#include "Online/OnlineSessionNames.h"
#include "OnlineSessionSettings.h"
#include "Kismet/GameplayStatics.h"
#include "GameMapsSettings.h"
#include "Containers/Ticker.h"

UMultiplayerSessionsSubsystem::UMultiplayerSessionsSubsystem():
	CreateSessionCompleteDelegate(FOnCreateSessionCompleteDelegate::CreateUObject(this, &ThisClass::OnCreateSessionComplete)),
	FindSessionsCompleteDelegate(FOnFindSessionsCompleteDelegate::CreateUObject(this, &ThisClass::OnFindSessionsComplete)),
	JoinSessionCompleteDelegate(FOnJoinSessionCompleteDelegate::CreateUObject(this, &ThisClass::OnJoinSessionComplete)),
	DestroySessionCompleteDelegate(FOnDestroySessionCompleteDelegate::CreateUObject(this, &ThisClass::OnDestroySessionComplete)),
	StartSessionCompleteDelegate(FOnStartSessionCompleteDelegate::CreateUObject(this, &ThisClass::OnStartSessionComplete))
{
}

bool UMultiplayerSessionsSubsystem::PrepareOperation(FUniqueNetIdRepl& UserId)
{
    if (IsOperationPending())
    {
        MPDebug(FString::Printf(TEXT("Another session operation is pending")), true);
        return false;
    }
    UWorld* World = GetWorld();
    IOnlineSubsystem* Subsystem = World ? Online::GetSubsystem(World) : nullptr;
    SessionInterface = Subsystem ? Subsystem->GetSessionInterface() : nullptr;
    const ULocalPlayer* LocalPlayer = World ? World->GetFirstLocalPlayerFromController() : nullptr;
    if (LocalPlayer) UserId = LocalPlayer->GetPreferredUniqueNetId();
    MPDebug(FString::Printf(TEXT("[OSS] World=%d provider=%s interface=%d player=%d netId=%d"), IsValid(World), Subsystem ? *Subsystem->GetSubsystemName().ToString() : TEXT("NONE"), SessionInterface.IsValid(), IsValid(LocalPlayer), UserId.IsValid()));
    if (!SessionInterface.IsValid() || !UserId.IsValid())
    {
        MPDebug(FString::Printf(TEXT("Invalid world, session interface or local player identity")), true);
        return false;
    }
    return true;
}

void UMultiplayerSessionsSubsystem::CreateSession(int32 NumPublicConnections, FString MatchType)
{
    FUniqueNetIdRepl UserId;
    if (!PrepareOperation(UserId) || NumPublicConnections <= 0)
    {
        MultiplayerOnCreateSessionComplete.Broadcast(false);
        return;
    }
    if (SessionInterface->GetNamedSession(NAME_GameSession))
    {
        bCreateSessionOnDestroy = true;
        LastNumPublicConnections = NumPublicConnections;
        LastMatchType = MatchType;
        DestroySession();
        return;
    }
    LastSessionSettings = MakeShared<FOnlineSessionSettings>();
    LastSessionSettings->bIsLANMatch = Online::GetSubsystem(GetWorld())->GetSubsystemName() == FName(TEXT("NULL"));
    LastSessionSettings->NumPublicConnections = NumPublicConnections;
    LastSessionSettings->bAllowJoinInProgress = true;
    LastSessionSettings->bAllowJoinViaPresence = true;
    LastSessionSettings->bShouldAdvertise = true;
    LastSessionSettings->bUsesPresence = true;
    LastSessionSettings->bUseLobbiesIfAvailable = true;
    LastSessionSettings->Set(FName(TEXT("MatchType")), MatchType, EOnlineDataAdvertisementType::ViaOnlineService);
    LastSessionSettings->BuildUniqueId = 1;
    MPDebug(FString::Printf(TEXT("CreateSession: %s, slots=%d"), *MatchType, NumPublicConnections), false);
    CreateSessionCompleteDelegateHandle = SessionInterface->AddOnCreateSessionCompleteDelegate_Handle(CreateSessionCompleteDelegate);
    if (!SessionInterface->CreateSession(*UserId, NAME_GameSession, *LastSessionSettings) && CreateSessionCompleteDelegateHandle.IsValid()) OnCreateSessionComplete(NAME_GameSession, false);
}

void UMultiplayerSessionsSubsystem::FindSessions(int32 MaxSearchResults)
{
    FUniqueNetIdRepl UserId;
    if (!PrepareOperation(UserId) || MaxSearchResults <= 0)
    {
        MultiplayerOnFindSessionsComplete.Broadcast(TArray<FOnlineSessionSearchResult>(), false);
        return;
    }
    LastSessionSearch = MakeShared<FOnlineSessionSearch>();
    LastSessionSearch->MaxSearchResults = MaxSearchResults;
    LastSessionSearch->bIsLanQuery = Online::GetSubsystem(GetWorld())->GetSubsystemName() == FName(TEXT("NULL"));
    if (!LastSessionSearch->bIsLanQuery) LastSessionSearch->QuerySettings.Set(SEARCH_LOBBIES, true, EOnlineComparisonOp::Equals);
    FindSessionsCompleteDelegateHandle = SessionInterface->AddOnFindSessionsCompleteDelegate_Handle(FindSessionsCompleteDelegate);
    MPDebug(FString::Printf(TEXT("FindSessions: limit=%d"), MaxSearchResults), false);
    if (!SessionInterface->FindSessions(*UserId, LastSessionSearch.ToSharedRef()) && FindSessionsCompleteDelegateHandle.IsValid()) OnFindSessionsComplete(false);
}

void UMultiplayerSessionsSubsystem::JoinSession(const FOnlineSessionSearchResult& SessionResult)
{
    MPDebug(TEXT("[J05] Subsystem JoinSession entered"));
    FUniqueNetIdRepl UserId;
    if (!PrepareOperation(UserId) || !SessionResult.IsValid())
    {
        MultiplayerOnJoinSessionComplete.Broadcast(EOnJoinSessionCompleteResult::UnknownError);
        return;
    }
    if (SessionInterface->GetNamedSession(NAME_GameSession))
    {
        MPDebug(TEXT("[J05 FAIL] Local GameSession already exists; restart client for clean test"), true);
        MultiplayerOnJoinSessionComplete.Broadcast(EOnJoinSessionCompleteResult::AlreadyInSession);
        return;
    }
    JoinSessionCompleteDelegateHandle = SessionInterface->AddOnJoinSessionCompleteDelegate_Handle(JoinSessionCompleteDelegate);
    MPDebug(FString::Printf(TEXT("JoinSession requested")), false);
    const bool bAccepted = SessionInterface->JoinSession(*UserId, NAME_GameSession, SessionResult);
    MPDebug(FString::Printf(TEXT("[J06] OSS JoinSession accepted=%d"), bAccepted), !bAccepted);
    if (!bAccepted && JoinSessionCompleteDelegateHandle.IsValid()) OnJoinSessionComplete(NAME_GameSession, EOnJoinSessionCompleteResult::UnknownError);
}

void UMultiplayerSessionsSubsystem::DestroySession()
{
    FUniqueNetIdRepl UserId;
    if (!PrepareOperation(UserId))
    {
        const bool bRecreate = bCreateSessionOnDestroy;
        bCreateSessionOnDestroy = false;
        MultiplayerOnDestroySessionComplete.Broadcast(false);
        if (bRecreate) MultiplayerOnCreateSessionComplete.Broadcast(false);
        return;
    }
    DestroySessionCompleteDelegateHandle = SessionInterface->AddOnDestroySessionCompleteDelegate_Handle(DestroySessionCompleteDelegate);
    MPDebug(FString::Printf(TEXT("DestroySession requested")), false);
    if (!SessionInterface->DestroySession(NAME_GameSession) && DestroySessionCompleteDelegateHandle.IsValid()) OnDestroySessionComplete(NAME_GameSession, false);
}

bool UMultiplayerSessionsSubsystem::IsOperationPending() const
{
    return CreateSessionCompleteDelegateHandle.IsValid() || FindSessionsCompleteDelegateHandle.IsValid() || JoinSessionCompleteDelegateHandle.IsValid() || DestroySessionCompleteDelegateHandle.IsValid() || StartSessionCompleteDelegateHandle.IsValid() || EndHandle.IsValid() || UpdateHandle.IsValid();
}

void UMultiplayerSessionsSubsystem::StartSession()
{
    FUniqueNetIdRepl Id;
    if (!PrepareOperation(Id) || !GetWorld() || GetWorld()->GetNetMode() == NM_Client || !SessionInterface->GetNamedSession(NAME_GameSession)) { MultiplayerOnStartSessionComplete.Broadcast(false); return; }
    StartSessionCompleteDelegateHandle = SessionInterface->AddOnStartSessionCompleteDelegate_Handle(StartSessionCompleteDelegate);
    MPDebug(TEXT("[P2 START] Requested"));
    if (!SessionInterface->StartSession(NAME_GameSession) && StartSessionCompleteDelegateHandle.IsValid()) OnStartSessionComplete(NAME_GameSession, false);
}

void UMultiplayerSessionsSubsystem::EndSession()
{
    FUniqueNetIdRepl Id;
    if (!PrepareOperation(Id) || !GetWorld() || GetWorld()->GetNetMode() == NM_Client || !SessionInterface->GetNamedSession(NAME_GameSession)) { MultiplayerOnEndSessionComplete.Broadcast(false); return; }
    EndHandle = SessionInterface->AddOnEndSessionCompleteDelegate_Handle(FOnEndSessionCompleteDelegate::CreateUObject(this, &ThisClass::OnEndComplete));
    MPDebug(TEXT("[P2 END] Requested"));
    if (!SessionInterface->EndSession(NAME_GameSession) && EndHandle.IsValid()) OnEndComplete(NAME_GameSession, false);
}

void UMultiplayerSessionsSubsystem::OnEndComplete(FName Name, bool bSuccess)
{
    if (Name != NAME_GameSession || !EndHandle.IsValid()) return;
    SessionInterface->ClearOnEndSessionCompleteDelegate_Handle(EndHandle);
    EndHandle.Reset();
    MPDebug(FString::Printf(TEXT("[P2 END] Complete=%d"), bSuccess), !bSuccess);
    MultiplayerOnEndSessionComplete.Broadcast(bSuccess);
}

void UMultiplayerSessionsSubsystem::UpdateSession(bool bAllowJoinInProgress)
{
    FUniqueNetIdRepl Id;
    if (!PrepareOperation(Id) || !GetWorld() || GetWorld()->GetNetMode() == NM_Client || !SessionInterface->GetNamedSession(NAME_GameSession)) { MultiplayerOnUpdateSessionComplete.Broadcast(false); return; }
    LastSessionSettings = MakeShared<FOnlineSessionSettings>(SessionInterface->GetNamedSession(NAME_GameSession)->SessionSettings);
    LastSessionSettings->bAllowJoinInProgress = bAllowJoinInProgress;
    UpdateHandle = SessionInterface->AddOnUpdateSessionCompleteDelegate_Handle(FOnUpdateSessionCompleteDelegate::CreateUObject(this, &ThisClass::OnUpdateComplete));
    MPDebug(TEXT("[P2 UPDATE] Requested"));
    if (!SessionInterface->UpdateSession(NAME_GameSession, *LastSessionSettings, true) && UpdateHandle.IsValid()) OnUpdateComplete(NAME_GameSession, false);
}

void UMultiplayerSessionsSubsystem::OnUpdateComplete(FName Name, bool bSuccess)
{
    if (Name != NAME_GameSession || !UpdateHandle.IsValid()) return;
    SessionInterface->ClearOnUpdateSessionCompleteDelegate_Handle(UpdateHandle);
    UpdateHandle.Reset();
    MPDebug(FString::Printf(TEXT("[P2 UPDATE] Complete=%d"), bSuccess), !bSuccess);
    MultiplayerOnUpdateSessionComplete.Broadcast(bSuccess);
}

void UMultiplayerSessionsSubsystem::LeaveSession()
{
    if (bLeaving || bShuttingDown) return;
    if (IsOperationPending()) { MPDebug(TEXT("[P2 LEAVE] Operation pending"), true); MultiplayerOnLeaveSessionComplete.Broadcast(false); return; }
    bLeaving = true;
    bCreateSessionOnDestroy = false;
    UWorld* World = GetWorld();
    IOnlineSubsystem* OSS = World ? Online::GetSubsystem(World) : nullptr;
    if (OSS) SessionInterface = OSS->GetSessionInterface();
    MPDebug(TEXT("[P2 LEAVE] Requested"));
    if (!SessionInterface.IsValid()) { FinishLeave(false); return; }
    if (!SessionInterface->GetNamedSession(NAME_GameSession)) { FinishLeave(true); return; }
    DestroySessionCompleteDelegateHandle = SessionInterface->AddOnDestroySessionCompleteDelegate_Handle(DestroySessionCompleteDelegate);
    if (!SessionInterface->DestroySession(NAME_GameSession) && DestroySessionCompleteDelegateHandle.IsValid()) OnDestroySessionComplete(NAME_GameSession, false);
}

void UMultiplayerSessionsSubsystem::ReturnToMainMenu()
{
    LeaveSession();
}

void UMultiplayerSessionsSubsystem::FinishLeave(bool bSuccess)
{
    bLeaving = false;
    MPDebug(FString::Printf(TEXT("[P2 LEAVE] Cleanup=%d; returning to default map"), bSuccess), !bSuccess);
    if (UWorld* World = GetWorld()) UGameplayStatics::OpenLevel(World, FName(*UGameMapsSettings::GetGameDefaultMap()), true);
    MultiplayerOnLeaveSessionComplete.Broadcast(bSuccess);
}

void UMultiplayerSessionsSubsystem::QueueRecovery()
{
    if (bRecoveryQueued || bLeaving || bShuttingDown) return;
    bRecoveryQueued = true;
    TWeakObjectPtr<UMultiplayerSessionsSubsystem> WeakThis(this);
    FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakThis](float)
    {
        auto* Self = WeakThis.Get();
        if (!Self || Self->bShuttingDown) return false;
        if (Self->IsOperationPending()) return true;
        Self->bRecoveryQueued = false;
        Self->LeaveSession();
        return false;
    }), 0.25f);
}

void UMultiplayerSessionsSubsystem::OnCreateSessionComplete(FName SessionName, bool bWasSuccessful)
{
    if (SessionName != NAME_GameSession || !CreateSessionCompleteDelegateHandle.IsValid()) return;
    if (SessionInterface) SessionInterface->ClearOnCreateSessionCompleteDelegate_Handle(CreateSessionCompleteDelegateHandle);
    CreateSessionCompleteDelegateHandle.Reset();
    MPDebug(FString::Printf(TEXT("CreateSession complete: %d"), bWasSuccessful), false);
    MultiplayerOnCreateSessionComplete.Broadcast(bWasSuccessful);
}

void UMultiplayerSessionsSubsystem::OnFindSessionsComplete(bool bWasSuccessful)
{
    if (!FindSessionsCompleteDelegateHandle.IsValid()) return;
    if (SessionInterface) SessionInterface->ClearOnFindSessionsCompleteDelegate_Handle(FindSessionsCompleteDelegateHandle);
    FindSessionsCompleteDelegateHandle.Reset();
    const TArray<FOnlineSessionSearchResult> Results = bWasSuccessful && LastSessionSearch.IsValid() ? LastSessionSearch->SearchResults : TArray<FOnlineSessionSearchResult>();
    MPDebug(FString::Printf(TEXT("FindSessions complete: %d, results=%d"), bWasSuccessful, Results.Num()), false);
    MultiplayerOnFindSessionsComplete.Broadcast(Results, bWasSuccessful);
}

void UMultiplayerSessionsSubsystem::OnJoinSessionComplete(FName SessionName, EOnJoinSessionCompleteResult::Type Result)
{
    if (SessionName != NAME_GameSession || !JoinSessionCompleteDelegateHandle.IsValid()) return;
    if (SessionInterface) SessionInterface->ClearOnJoinSessionCompleteDelegate_Handle(JoinSessionCompleteDelegateHandle);
    JoinSessionCompleteDelegateHandle.Reset();
    MPDebug(FString::Printf(TEXT("JoinSession complete: %d"), static_cast<int32>(Result)), false);
    MultiplayerOnJoinSessionComplete.Broadcast(Result);
}

void UMultiplayerSessionsSubsystem::OnDestroySessionComplete(FName SessionName, bool bWasSuccessful)
{
    if (SessionName != NAME_GameSession || !DestroySessionCompleteDelegateHandle.IsValid()) return;
    if (SessionInterface) SessionInterface->ClearOnDestroySessionCompleteDelegate_Handle(DestroySessionCompleteDelegateHandle);
    DestroySessionCompleteDelegateHandle.Reset();
    const bool bRecreate = bCreateSessionOnDestroy;
    bCreateSessionOnDestroy = false;
    MPDebug(FString::Printf(TEXT("DestroySession complete: %d"), bWasSuccessful), false);
    MultiplayerOnDestroySessionComplete.Broadcast(bWasSuccessful);
    if (bLeaving) { FinishLeave(bWasSuccessful); return; }
    if (bRecreate)
    {
        if (bWasSuccessful) CreateSession(LastNumPublicConnections, LastMatchType);
        else MultiplayerOnCreateSessionComplete.Broadcast(false);
    }
}

void UMultiplayerSessionsSubsystem::OnStartSessionComplete(FName SessionName, bool bWasSuccessful)
{
    if (SessionName != NAME_GameSession || !StartSessionCompleteDelegateHandle.IsValid()) return;
    if (SessionInterface) SessionInterface->ClearOnStartSessionCompleteDelegate_Handle(StartSessionCompleteDelegateHandle);
    StartSessionCompleteDelegateHandle.Reset();
    MPDebug(FString::Printf(TEXT("[P2 START] Complete=%d"), bWasSuccessful), !bWasSuccessful);
    MultiplayerOnStartSessionComplete.Broadcast(bWasSuccessful);
}

bool UMultiplayerSessionsSubsystem::ResolveConnectString(FString& Address) const
{
    Address.Reset();
    const bool bResolved = SessionInterface.IsValid() && SessionInterface->GetResolvedConnectString(NAME_GameSession, Address) && !Address.IsEmpty();
    MPDebug(FString::Printf(TEXT("[J09] Resolve address success=%d address=%s"), bResolved, *Address), !bResolved);
    return bResolved;
}

void UMultiplayerSessionsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    if (GEngine)
    {
        NetworkDebugHandle = GEngine->OnNetworkFailure().AddWeakLambda(this, [this](UWorld* World, UNetDriver* Driver, ENetworkFailure::Type Failure, const FString& Error)
        {
            if (World && World == GetWorld()) { MPDebug(FString::Printf(TEXT("[NETWORK FAIL] type=%d driver=%s error=%s"), static_cast<int32>(Failure), *GetNameSafe(Driver), *Error), true); QueueRecovery(); }
        });
        TravelDebugHandle = GEngine->OnTravelFailure().AddWeakLambda(this, [this](UWorld* World, ETravelFailure::Type Failure, const FString& Error)
        {
            if (World && World == GetWorld()) { MPDebug(FString::Printf(TEXT("[TRAVEL FAIL] type=%d error=%s"), static_cast<int32>(Failure), *Error), true); QueueRecovery(); }
        });
    }
}

void UMultiplayerSessionsSubsystem::Deinitialize()
{
    bShuttingDown = true;
    if (GEngine)
    {
        GEngine->OnNetworkFailure().Remove(NetworkDebugHandle);
        GEngine->OnTravelFailure().Remove(TravelDebugHandle);
    }
    if (SessionInterface.IsValid())
    {
        if (CreateSessionCompleteDelegateHandle.IsValid()) SessionInterface->ClearOnCreateSessionCompleteDelegate_Handle(CreateSessionCompleteDelegateHandle);
        if (FindSessionsCompleteDelegateHandle.IsValid()) SessionInterface->ClearOnFindSessionsCompleteDelegate_Handle(FindSessionsCompleteDelegateHandle);
        if (JoinSessionCompleteDelegateHandle.IsValid()) SessionInterface->ClearOnJoinSessionCompleteDelegate_Handle(JoinSessionCompleteDelegateHandle);
        if (DestroySessionCompleteDelegateHandle.IsValid()) SessionInterface->ClearOnDestroySessionCompleteDelegate_Handle(DestroySessionCompleteDelegateHandle);
        if (StartSessionCompleteDelegateHandle.IsValid()) SessionInterface->ClearOnStartSessionCompleteDelegate_Handle(StartSessionCompleteDelegateHandle);
        if (EndHandle.IsValid()) SessionInterface->ClearOnEndSessionCompleteDelegate_Handle(EndHandle);
        if (UpdateHandle.IsValid()) SessionInterface->ClearOnUpdateSessionCompleteDelegate_Handle(UpdateHandle);
    }
    CreateSessionCompleteDelegateHandle.Reset();
    FindSessionsCompleteDelegateHandle.Reset();
    JoinSessionCompleteDelegateHandle.Reset();
    DestroySessionCompleteDelegateHandle.Reset();
    StartSessionCompleteDelegateHandle.Reset();
    bCreateSessionOnDestroy = false;
    SessionInterface.Reset();
    LastSessionSearch.Reset();
    LastSessionSettings.Reset();
    Super::Deinitialize();
}
