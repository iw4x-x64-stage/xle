// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-only WITH AdditionRef-IW4x-Exception-1.1

#include <libxle/service-social.hxx>

#include <boost/json/array.hpp>
#include <boost/json/object.hpp>
#include <boost/json/serialize.hpp>


using namespace std;

namespace xle
{
  namespace json = boost::json;

  using boost::asio::awaitable;

  // The social network of the friends (see social_service).
  //
  static const char legacy_network[] = "LegacyXboxLive";

  social_service::
  social_service (social_store& s, social_settings ss)
    : store_ (s),
      settings_ (move (ss))
  {
  }

  string_view social_service::
  audience () const noexcept
  {
    return "https://social.xboxlive.com";
  }

  bool social_service::
  match (const request_target& t) const
  {
    const strings& p (t.path);
    return p.size () == 3 && p[0] == "users" && p[2] == "people";
  }

  awaitable<service_reply> social_service::
  handle (const caller& c,
          http_method m,
          const request_target& t,
          string_view)
  {
    if (m != http_method::get)
      co_return service_method_error (m, {http_method::get});

    // Parse the user and the query parameters.
    //
    relationship_view v (relationship_view::all);
    size_t start (0);
    size_t count (settings_.max_items);
    try
    {
      if (const xuid u (parse_user (t.path[1])); u != c.user)
        co_return service_error (403,
                                 "people list of user {} is not the "
                                 "caller's",
                                 to_underlying (u));

      if (optional<const string&> s = t.parameter ("view"))
        v = to_relationship_view (*s);

      if (optional<const string&> s = t.parameter ("startIndex"))
        start = parse_unsigned (*s, "start index");

      if (optional<const string&> s = t.parameter ("maxItems"))
        count = min<uint64_t> (parse_unsigned (*s, "maximum items"), count);
    }
    catch (const std::invalid_argument& e)
    {
      co_return service_error (400, "{}", e.what ());
    }

    // List the people.
    //
    const people_page pp (co_await store_.people (c.user, v, start, count));

    json::array ps;
    for (const person& x: pp.people)
    {
      json::array ns;
      if (x.following_caller)
        ns.emplace_back (legacy_network);

      ps.emplace_back (json::object {
        {"xuid",              to_string (to_underlying (x.user))},
        {"isFavorite",        x.favorite},
        {"isFollowingCaller", x.following_caller},
        {"socialNetworks",    move (ns)}});
    }

    json::object r {
      {"totalCount", pp.total},
      {"people",     move (ps)}};

    co_return service_reply {200, json::serialize (r), string ()};
  }
}
