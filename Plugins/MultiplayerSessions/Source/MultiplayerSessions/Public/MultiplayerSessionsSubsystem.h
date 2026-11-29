// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "OnlineSubsystemTypes.h"
#include "GameFramework/OnlineReplStructs.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Interfaces/OnlineSessionInterface.h"

#include "MultiplayerSessionsSubsystem.generated.h"

//
// Declaring our own custom delegates for the Menu class to bind callbacks to
//

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMultiplayerOnCreateSessionComplete, bool, bWasSuccessful);
DECLARE_MULTICAST_DELEGATE_TwoParams(FMultiplayerOnFindSessionsComplete, const TArray<FOnlineSessionSearchResult>& SessionResults, bool bWasSuccessful);
DECLARE_MULTICAST_DELEGATE_OneParam(FMultiplayerOnJoinSessionComplete, EOnJoinSessionCompleteResult::Type Result);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMultiplayerOnDestroySessionComplete, bool, bWasSuccessful);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMultiplayerOnStartSessionComplete, bool, bWasSuccessful);

/**
 * 
 */
UCLASS()
class MULTIPLAYERSESSIONS_API UMultiplayerSessionsSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
	

public:

	UMultiplayerSessionsSubsystem();
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	bool ResolveConnectString(FString& Address) const;

	// To handle session functionality. The Menu class will call these functions

	void CreateSession(int32 NumPublicConnections, FString MatchType);
	void FindSessions(int32 MaxSearchResults);
	void JoinSession(const FOnlineSessionSearchResult& SessionResult);
	void DestroySession();
	UFUNCTION(BlueprintCallable, Category="Multiplayer|Lifecycle")
	void StartSession();
	UFUNCTION(BlueprintCallable, Category="Multiplayer|Lifecycle")
	void EndSession();
	UFUNCTION(BlueprintCallable, Category="Multiplayer|Lifecycle")
	void UpdateSession(bool bAllowJoinInProgress);
	UFUNCTION(BlueprintCallable, Category="Multiplayer|Lifecycle")
	void LeaveSession();
	UFUNCTION(BlueprintCallable, Category="Multiplayer|Lifecycle")
	void ReturnToMainMenu();
	UFUNCTION(BlueprintPure, Category="Multiplayer|Lifecycle")
	bool IsOperationPending() const;
	UPROPERTY(BlueprintAssignable, Category="Multiplayer|Lifecycle")
	FMultiplayerOnStartSessionComplete MultiplayerOnEndSessionComplete;
	UPROPERTY(BlueprintAssignable, Category="Multiplayer|Lifecycle")
	FMultiplayerOnStartSessionComplete MultiplayerOnUpdateSessionComplete;
	UPROPERTY(BlueprintAssignable, Category="Multiplayer|Lifecycle")
	FMultiplayerOnStartSessionComplete MultiplayerOnLeaveSessionComplete;

	//
	// Our own custom delegates for the Menu class to bind callbacks to
	//

	FMultiplayerOnCreateSessionComplete MultiplayerOnCreateSessionComplete;
	FMultiplayerOnFindSessionsComplete MultiplayerOnFindSessionsComplete;
	FMultiplayerOnJoinSessionComplete MultiplayerOnJoinSessionComplete;
	FMultiplayerOnDestroySessionComplete MultiplayerOnDestroySessionComplete;
	UPROPERTY(BlueprintAssignable, Category="Multiplayer|Lifecycle")
	FMultiplayerOnStartSessionComplete MultiplayerOnStartSessionComplete;

protected:

	//
	// Internal callbacks for the delegates we'll add to the online session interface delegate list.
	// These don't need to be called outside of this class.
	//

	void OnCreateSessionComplete(FName SessionName, bool bWasSuccessful);
	void OnFindSessionsComplete(bool bWasSuccessful);
	void OnJoinSessionComplete(FName SessionName, EOnJoinSessionCompleteResult::Type Result);
	void OnDestroySessionComplete(FName SessionName, bool bWasSuccessful);
	void OnStartSessionComplete(FName SessionName, bool bWasSuccessful);

private:

	FDelegateHandle EndHandle, UpdateHandle;
	bool bLeaving = false;
	bool bRecoveryQueued = false;
	bool bShuttingDown = false;
	void OnEndComplete(FName Name, bool bSuccess);
	void OnUpdateComplete(FName Name, bool bSuccess);
	void QueueRecovery();
	void FinishLeave(bool bSuccess);
	FDelegateHandle NetworkDebugHandle;
	FDelegateHandle TravelDebugHandle;
	bool PrepareOperation(FUniqueNetIdRepl& UserId);
	IOnlineSessionPtr SessionInterface;	
	TSharedPtr<FOnlineSessionSettings> LastSessionSettings;
	TSharedPtr<FOnlineSessionSearch> LastSessionSearch;

	//
	//  To add to the online session interface delegate list. 
	// We'll bind our MultiplayerSessionsSubsystem internal callbacks to these.
	//

	FOnCreateSessionCompleteDelegate CreateSessionCompleteDelegate;
	FDelegateHandle CreateSessionCompleteDelegateHandle;

	FOnFindSessionsCompleteDelegate FindSessionsCompleteDelegate;
	FDelegateHandle FindSessionsCompleteDelegateHandle;

	FOnJoinSessionCompleteDelegate JoinSessionCompleteDelegate;
	FDelegateHandle JoinSessionCompleteDelegateHandle;

	FOnDestroySessionCompleteDelegate DestroySessionCompleteDelegate;
	FDelegateHandle DestroySessionCompleteDelegateHandle;

	FOnStartSessionCompleteDelegate StartSessionCompleteDelegate;
	FDelegateHandle StartSessionCompleteDelegateHandle;

	bool bCreateSessionOnDestroy{ false };
	int32 LastNumPublicConnections;
	FString LastMatchType;


};
