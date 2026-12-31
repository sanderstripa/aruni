// Aruni Chromium port. Only installed in the browser's trusted WebUI shell.
#ifndef CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_MESSAGE_HANDLER_H_
#define CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_MESSAGE_HANDLER_H_

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "base/callback_list.h"
#include "base/files/file_path.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "base/task/cancelable_task_tracker.h"
#include "base/threading/sequence_bound.h"
#include "base/timer/timer.h"
#include "base/values.h"
#include "build/build_config.h"
#include "chrome/browser/importer/importer_progress_observer.h"
#include "components/history/core/browser/history_types.h"
#include "components/history/core/browser/url_row.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model_observer.h"
#include "chrome/browser/ui/thumbnails/thumbnail_image.h"
#include "components/bookmarks/browser/base_bookmark_model_observer.h"
#include "components/bookmarks/browser/bookmark_model.h"
#include "components/download/content/public/all_download_item_notifier.h"
#include "components/omnibox/browser/autocomplete_controller.h"
#include "components/prefs/pref_change_registrar.h"
#include "components/reading_list/core/reading_list_model.h"
#include "components/reading_list/core/reading_list_model_observer.h"
#include "content/public/browser/weak_document_ptr.h"
#include "content/public/browser/web_ui_message_handler.h"
#include "content/public/browser/browsing_data_remover.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "ui/shell_dialogs/select_file_dialog.h"

class BrowserWindowInterface;
class ExternalProcessImporterHost;
class ImporterList;
class Profile;
class ScopedProfileKeepAlive;
namespace extensions {
class PasswordsPrivateDelegate;
}
namespace password_manager {
class PasswordImporter;
struct ImportResults;
}
namespace os_crypt_async {
class Encryptor;
}
namespace views {
class Widget;
}
class AruniTabsHtmlParser;
namespace content {
class RenderFrameHost;
class WeakDocumentPtr;
}
namespace aruni {
class VideoRequest;
}
namespace performance_manager {
class PageNode;
}
namespace performance_manager::freezing {
class FreezingVote;
}
class AruniTranslationDownload;
class AruniProfileWriter;
class AruniMessageHandler : public content::WebUIMessageHandler,
                            public TabStripModelObserver,
                            private importer::ImporterProgressObserver,
                            private AutocompleteController::Observer,
                            private ui::SelectFileDialog::Listener,
                            private bookmarks::BaseBookmarkModelObserver,
                            private ReadingListModelObserver,
                            private content::BrowsingDataRemover::Observer,
                            private download::AllDownloadItemNotifier::Observer {
 public:
  friend class AruniProfileWriter;
  explicit AruniMessageHandler(BrowserWindowInterface* browser);
  ~AruniMessageHandler() override;
  void RegisterMessages() override;
  void OnJavascriptDisallowed() override;
  void OnTabStripModelChanged(TabStripModel*, const TabStripModelChange&,
                              const TabStripSelectionChange&) override;
  void OnTabChangedAt(tabs::TabInterface*, TabChangeType) override;

 private:
  void Request(const base::ListValue& args);
  base::DictValue Snapshot() const;
  base::DictValue Settings() const;
  void ScheduleState();
  void ScheduleUpdate();
  void SendState();
  void Reply(const base::Value& id, bool success, base::Value result);
  int IndexForId(const base::Value& id) const;
  void OnManagerInitialized(content::DownloadManager* manager) override;
  void OnDownloadCreated(content::DownloadManager* manager,
                         download::DownloadItem* item) override;
  void OnDownloadUpdated(content::DownloadManager* manager,
                         download::DownloadItem* item) override;
  void OnDownloadRemoved(content::DownloadManager* manager,
                         download::DownloadItem* item) override;
  void ScheduleDownloads();
  void SyncOverviewThumbnails();
  void ReplyWithAddressSuggestions(const base::Value& id, const std::string& query);
  void AddSearchSuggestions(base::Value id, std::u16string query,
                            base::ListValue matches, unsigned revision);
  void OnResultChanged(AutocompleteController* controller, bool) override;
  void FinishSearchSuggestions();
  void SyncSelectedSearchEngine();
  void SyncCosmeticFilters();
  content::WeakDocumentPtr image_preview_document_;
  void SyncImagePreview();
  void CaptureVisionRegion(content::WebContents* contents);
  void SyncCookieConsent();
  content::WeakDocumentPtr consent_document_;
  void SyncVideoDocuments();
  void ReceiveVideoRequest(int tab_id, int generation, base::Value request);
  void ReplyToVideo(int tab_id, int generation, std::string_view id, base::DictValue reply);
  std::optional<base::DictValue> LoadVideoPreferences() const;
  bool SaveVideoPreferences(base::DictValue preferences);
  void SyncVideoPreferenceWatches();
  void HandleVideoSettings(base::Value id, base::Value payload);
  void StartVideoAuthorization(base::Value id);
  void CompleteVideoAuthorization(content::RenderFrameHost* frame);
  void FinishVideoAuthorization(content::WeakDocumentPtr document, std::string_view error);
  void SyncBackgroundTabs(bool optimize_now);
  void ImportStarted() override;
  void ImportItemStarted(user_data_importer::ImportItem item) override;
  void ImportItemEnded(user_data_importer::ImportItem item) override;
  void ImportEnded() override;
  void CancelImportForShutdown();
  void ImportPasswordFile(const base::FilePath& path, Profile* target);
  void StartPasswordFileImport(base::Value request_id, base::FilePath path, std::string csv);
  void ImportTabsFile(const base::FilePath& path, Profile* target);
  void ImportChromiumProfile(const base::FilePath& directory, Profile* target);
  void ApplyChromiumBookmarkRows(base::Value request_id, base::WeakPtr<Profile> target,
                                 base::ListValue rows, std::optional<std::vector<GURL>> tabs,
                                 int attempts_left);
  void FinishChromiumProfileImport(base::WeakPtr<Profile> target,
                                  std::optional<std::vector<GURL>> tabs);
  void OnPasswordFileImported(const password_manager::ImportResults& result);
  // Import 3.0: per-category counts, unified duplicate skipping, attachments.
  void ImportRecord(std::string_view key, int imported, int skipped, int failed,
                    std::string_view status = "ok", std::string_view message = {});
  void ImportHistoryRows(base::WeakPtr<Profile> target, history::URLRows rows,
                         history::VisitSource source);
  void OpenImportedTabs(const base::FilePath& target_path, std::vector<GURL> urls, int skipped);
  base::DictValue RegisterImportFile(const std::string& kind, const base::FilePath& path);
  void ImportPhaseEnded();
  void AdvanceImport();
  void ReplyImport();
  void FileSelected(const ui::SelectedFileInfo& file, int index) override;
  void FileSelectionCanceled() override;
  void OnBrowsingDataRemoverDone(uint64_t failed_data_types) override;
  void BookmarkModelChanged() override;
  void BookmarkNodeFaviconChanged(const bookmarks::BookmarkNode*) override;
  void BookmarkModelBeingDeleted() override;
  void ReadingListModelLoaded(const ReadingListModel*) override;
  void ReadingListDidApplyChanges(ReadingListModel*) override;
  void ReadingListModelBeingShutdown(const ReadingListModel*) override;
  void OnOverviewThumbnail(std::string id,
                           ThumbnailImage::CompressedThumbnailData image);
  void OnTabPreviewThumbnail(std::string id,
                             ThumbnailImage::CompressedThumbnailData image);

  struct OverviewThumbnail {
    scoped_refptr<ThumbnailImage> source;
    std::unique_ptr<ThumbnailImage::Subscription> subscription;
    std::string url;
  };

  raw_ptr<BrowserWindowInterface> browser_;
  PrefChangeRegistrar settings_observer_;
  base::ScopedObservation<bookmarks::BookmarkModel,
                          bookmarks::BookmarkModelObserver> bookmarks_observer_{this};
  base::ScopedObservation<ReadingListModel, ReadingListModelObserver> reading_observer_{this};
  bool reading_list_pending_ = false;
  std::unique_ptr<download::AllDownloadItemNotifier> downloads_;
  bool downloads_pending_ = false;
  bool tab_state_pending_ = false;
  bool state_pending_ = false;
  std::optional<base::DictValue> last_sent_state_;
  bool sidebar_visible_ = false;
  bool overview_visible_ = false;
  bool overview_prewarm_ = false;
  base::OneShotTimer overview_prewarm_timer_;
  std::map<std::string, OverviewThumbnail> overview_thumbnails_;
  base::OneShotTimer overview_thumbnail_timer_;
  base::TimeTicks overview_opened_at_;
  // Aruni: hover preview of one inactive tab (the images Chromium's tab hover card uses).
  OverviewThumbnail tab_preview_;
  std::string tab_preview_id_;
  std::string tab_preview_title_;
  std::string tab_preview_host_;
  bool bookmarks_sidebar_visible_ = false;
  bool bookmarks_auto_visible_ = false;
  base::CancelableTaskTracker history_queries_;
  std::unique_ptr<AutocompleteController> search_suggestions_;
  base::Value search_request_id_;
  base::ListValue search_matches_;
  base::OneShotTimer search_timeout_;
  base::CallbackListSubscription search_engine_loaded_;
  base::CallbackListSubscription permission_prompts_changed_;
  struct TranslationSession {
    int generation;
    int token;
    bool restoring = false;
  };
  std::map<int, TranslationSession> translation_sessions_;
  std::map<int, base::DictValue> private_translation_settings_;
  struct ReaderSession {
    int generation;
    base::DictValue article;
    bool active;
  };
  std::map<int, ReaderSession> reader_sessions_;
  std::map<int, std::pair<int, bool>> cosmetic_documents_;
  base::OneShotTimer cosmetic_timer_;
  base::RepeatingTimer video_poll_;
  struct VideoDocument;
  std::map<int, std::unique_ptr<VideoDocument>> video_documents_;
  int next_video_generation_ = 0;
  base::DictValue private_video_preferences_;
  scoped_refptr<os_crypt_async::Encryptor> video_encryptor_;
  bool video_encryptor_pending_ = false;
  std::string video_preferences_revision_;
#if BUILDFLAG(IS_WIN)
  std::unique_ptr<aruni::VideoRequest> video_auth_request_;
  std::string video_auth_state_;
  std::string video_auth_verifier_;
  base::TimeTicks video_auth_expiration_;
#endif
  base::RepeatingTimer background_tabs_timer_;
  struct BackgroundTab {
    base::TimeTicks hidden_since;
    bool manually_paused = false;
    base::WeakPtr<performance_manager::PageNode> page;
    std::unique_ptr<performance_manager::freezing::FreezingVote> vote;
  };
  std::map<int, BackgroundTab> background_tabs_;
  std::unique_ptr<ImporterList> import_sources_;
  unsigned int import_catalog_generation_ = 0;
  bool import_catalog_loading_ = false;
  std::string picking_import_file_kind_;
  std::map<std::string, base::FilePath> import_files_;
  std::map<std::string, user_data_importer::SourceProfile> import_portable_profiles_;
  std::map<std::string, user_data_importer::SourceProfile> import_chromium_profiles_;
  std::set<base::FilePath> import_firefox_sessions_;
  base::FilePath pending_firefox_session_;
  base::WeakPtr<Profile> pending_firefox_target_;
  unsigned int import_file_generation_ = 0;
  raw_ptr<ExternalProcessImporterHost> import_host_ = nullptr;
  std::unique_ptr<ScopedProfileKeepAlive> import_target_keep_alive_;
  scoped_refptr<extensions::PasswordsPrivateDelegate> import_password_delegate_;
  // Keeps the profile password delegate alive for the Passwords settings.
  scoped_refptr<extensions::PasswordsPrivateDelegate> passwords_delegate_;
  std::unique_ptr<password_manager::PasswordImporter> password_importer_;
  base::SequenceBound<AruniTabsHtmlParser> import_tabs_parser_;
  size_t import_password_conflicts_ = 0;
  // CSV rows whose site/username already existed before the import.
  size_t import_password_known_ = 0;
  base::Value import_request_;
  uint16_t import_selected_ = 0;
  uint16_t import_completed_ = 0;
  bool import_cancelled_ = false;
  base::DictValue import_report_;
  std::string import_running_;
  int import_pending_writes_ = 0;
  bool import_phase_done_ = false;
  base::FilePath import_csv_attachment_;
  base::WeakPtr<Profile> import_target_;
  base::CancelableTaskTracker import_history_tracker_;
  int next_translation_token_ = 0;
  std::vector<std::unique_ptr<AruniTranslationDownload>> translation_loaders_;
  std::vector<std::unique_ptr<network::SimpleURLLoader>> city_loaders_;
  scoped_refptr<ui::SelectFileDialog> file_dialog_;
  base::Value file_dialog_request_;
  bool exporting_bookmarks_ = false;
  base::ScopedObservation<content::BrowsingDataRemover,
                          content::BrowsingDataRemover::Observer> site_removal_{this};
  base::Value site_removal_request_;
  unsigned search_revision_ = 0;
  base::WeakPtrFactory<AruniMessageHandler> weak_factory_{this};
};
#endif
