#pragma once

// CrossRetro's own web pages: the Wikipedia and Study helpers and SEND A LINK, which run in a
// phone or computer browser and write to the card or talk to the device. They
// are served from the CrossRetro repository's GitHub Pages (the site/ folder), so
// a QR code on this device never points at somebody else's host.
//
// One constant, so moving the pages is one edit. The *Shown forms are what the
// screen prints under a QR code, without the scheme.
namespace crossretro_site {

#define CROSSRETRO_SITE_HOST "hakarune.github.io/CrossRetro"

constexpr const char* kWikipediaUrl = "https://" CROSSRETRO_SITE_HOST "/wikipedia";
constexpr const char* kWikipediaShown = CROSSRETRO_SITE_HOST "/wikipedia";
constexpr const char* kStudyUrl = "https://" CROSSRETRO_SITE_HOST "/study";
constexpr const char* kStudyShown = CROSSRETRO_SITE_HOST "/study";
// SEND A LINK: the page that hands a web address to the reader over Bluetooth.
constexpr const char* kLinkUrl = "https://" CROSSRETRO_SITE_HOST "/link/";
constexpr const char* kLinkShown = CROSSRETRO_SITE_HOST "/link";

}  // namespace crossretro_site
