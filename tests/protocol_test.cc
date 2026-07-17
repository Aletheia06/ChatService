#include "common/Json.h"
#include "common/Protocol.h"

#include <string>

namespace
{

bool parseLine(const std::string& line, chatservice::JsonObject* object)
{
  std::string error;
  return chatservice::parseJsonObject(chatservice::trimCopy(line),
                                      object,
                                      &error);
}

}  // namespace

int main()
{
  chatservice::JsonObject object;
  std::string error;

  if (!chatservice::parseJsonObject(
          "{\"type\":\"private\",\"target\":\"alice\",\"message\":\"hello\"}",
          &object,
          &error))
  {
    return 1;
  }
  if (object["type"] != "private" ||
      object["target"] != "alice" ||
      object["message"] != "hello")
  {
    return 1;
  }

  const std::string serialized = chatservice::serializeJsonObject(object);
  chatservice::JsonObject roundTrip;
  if (!chatservice::parseJsonObject(serialized, &roundTrip, &error))
  {
    return 1;
  }
  if (roundTrip["message"] != "hello")
  {
    return 1;
  }

  std::string line;
  if (!chatservice::buildRequestFromCommand(
          "LOGIN alice password123", &line, &error) ||
      !parseLine(line, &object) ||
      object["type"] != "login" ||
      object["username"] != "alice" ||
      object["password"] != "password123" ||
      object["sent_at_us"].empty())
  {
    return 1;
  }

  if (!chatservice::buildRequestFromCommand(
          "REGISTER bob password123 Bob Smith", &line, &error) ||
      !parseLine(line, &object) ||
      object["type"] != "register" ||
      object["display_name"] != "Bob Smith")
  {
    return 1;
  }

  if (!chatservice::buildRequestFromCommand(
          "PRIVATE bob hello there", &line, &error) ||
      !parseLine(line, &object) ||
      object["target"] != "bob" ||
      object["message"] != "hello there" ||
      object["client_message_id"].empty())
  {
    return 1;
  }

  if (!chatservice::buildRequestFromCommand(
          "ROOM_MSG lobby hello room", &line, &error) ||
      !parseLine(line, &object) ||
      object["type"] != "room_msg" ||
      object["room"] != "lobby" ||
      object["message"] != "hello room" ||
      object["client_message_id"].empty())
  {
    return 1;
  }

  if (!chatservice::parseJsonObject(
          "{\"type\":\"history_private\",\"peer\":\"alice\",\"limit\":50}",
          &object,
          &error) ||
      object["type"] != "history_private" ||
      object["limit"] != "50")
  {
    return 1;
  }

  if (!chatservice::parseJsonObject(
          "{\"type\":\"webrtc_offer\",\"sdp\":{\"type\":\"offer\","
          "\"sdp\":\"v=0\\r\\n\"},\"flags\":[true,false,null]}",
          &object,
          &error) ||
      object["type"] != "webrtc_offer" ||
      object["sdp"] != "{\"type\":\"offer\",\"sdp\":\"v=0\\r\\n\"}" ||
      object["flags"] != "[true,false,null]")
  {
    return 1;
  }

  if (!chatservice::buildRequestFromCommand(
          "HISTORY_PRIVATE bob 25", &line, &error) ||
      !parseLine(line, &object) ||
      object["type"] != "history_private" ||
      object["peer"] != "bob" ||
      object["limit"] != "25")
  {
    return 1;
  }

  if (!chatservice::buildRequestFromCommand(
          "SEARCH_PRIVATE bob release blocker", &line, &error) ||
      !parseLine(line, &object) ||
      object["type"] != "search_history" ||
      object["conversation_type"] != "private" ||
      object["conversation_id"] != "bob" ||
      object["query"] != "release blocker")
  {
    return 1;
  }

  if (!chatservice::buildRequestFromCommand(
          "SEARCH_ROOM lobby deployment note", &line, &error) ||
      !parseLine(line, &object) ||
      object["type"] != "search_history" ||
      object["conversation_type"] != "room" ||
      object["conversation_id"] != "lobby" ||
      object["query"] != "deployment note")
  {
    return 1;
  }

  if (chatservice::buildRequestFromCommand("PRIVATE bob", &line, &error))
  {
    return 1;
  }

  if (!chatservice::isValidName("room-1") ||
      chatservice::isValidName("bad room"))
  {
    return 1;
  }

  return 0;
}
