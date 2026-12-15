#pragma once
#include "planeslate/services.hpp"
#include <functional>
#include "planeslate/psram_allocator.hpp"

namespace planeslate {
// Catalog data stays on SD. A lookup reads logarithmically many 256-byte index
// records and at most one 8-KiB JSON row, never the whole table into memory.
bool validate_catalog_manifest(Files&, const std::string&, bool verify_files, std::string* error = nullptr);
// One live Files instance and its immutable generation, on the SD owner only.
// Never persisted across reboot; invalidate after writes, remount or activation.
class CatalogVerificationCache {
public:
    void invalidate(){source_=nullptr;manifest_.clear();}
    bool verified(const Files& files,const std::string& manifest)const{return source_==&files&&manifest_==manifest;}
    unsigned full_checks()const{return full_checks_;}
    unsigned hits()const{return hits_;}
    std::uint64_t verification_us()const{return verification_us_;}
private:
    friend bool verify_catalog_generation(Files&,const std::string&,std::string*);
    const Files* source_=nullptr;
    std::string manifest_;
    unsigned full_checks_=0,hits_=0;
    std::uint64_t verification_us_=0;
};
bool verify_catalog_generation(Files&,const std::string&,std::string* error=nullptr);
struct PlacesCatalog {std::shared_ptr<const std::uint8_t> data;std::size_t bytes=0;};
// Invoke on the SD owner. One bounded compressed buffer, SHA-256 checked before use.
PlacesCatalog load_places_catalog(Files&,std::function<std::uint8_t*(std::size_t)>,std::function<void(std::uint8_t*)>);
struct Image;
struct AllianceMember {
    std::string id,name,icao;
};
struct AirlineAlliance {
    std::string id,name,description_de,description_en,wikipedia_de,wikipedia_en;
    std::shared_ptr<const Image> logo;
    std::vector<AllianceMember,detail::PsramAllocator<AllianceMember>> members;
};
class CatalogLibrary {
public:
    explicit CatalogLibrary(Files& files) : files_(files) {}
    Blob lookup(const std::string& table, const std::string& key);
    Blob registration(const std::string& registration);
    std::shared_ptr<const AirlineAlliance> alliance_for(const std::string& operating_airline_id,ServiceRole role);
    // Older catalogs lack the ambiguity marker. Prove uniqueness from their
    // complete local airline table once per generation, without guessing.
    bool unambiguous_airline_icao(const std::string&);
    const std::string& version() const { return version_; }
    void invalidate() { manifest_.clear(); version_.clear(); airline_counts_.reset(); alliance_data_.reset(); }
private:
    Files& files_;
    std::string manifest_, version_;
    std::shared_ptr<std::uint8_t> airline_counts_;
    struct AllianceData;
    std::shared_ptr<AllianceData> alliance_data_;
    ReadStatus activate();
};
class CatalogResolver {
public:
    explicit CatalogResolver(Files& files,std::size_t cache_limit=max_aircraft): files_(files), library_(files), cache_limit_(cache_limit?cache_limit:1) {}
    // Refresh once per data-task iteration; cached identities stay bounded.
    void refresh(bool storage_ready);
    void enrich(Aircraft&);
    std::size_t cached_entries()const{return cache_.size();}
    std::size_t cached_bytes()const;
private:
    Files& files_;
    CatalogLibrary library_;
    std::string manifest_;
    bool ready_=false;
    std::size_t cache_limit_;
    using CacheValue=std::pair<const std::string,std::shared_ptr<const CatalogIdentity>>;
    std::map<std::string,std::shared_ptr<const CatalogIdentity>,std::less<std::string>,detail::PsramAllocator<CacheValue>> cache_;
};
} // namespace planeslate
