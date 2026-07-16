'use strict';

window.ChatProtocol = Object.freeze({
  SERVER_TYPES: Object.freeze({
    OK: 'ok',
    ERROR: 'error',
    REGISTER_RESULT: 'register_result',
    LOGIN_RESULT: 'login_result',
    LOGOUT_RESULT: 'logout_result',
    USERS: 'users',
    FRIENDS: 'friends',
    FRIEND_REQUESTS: 'friend_requests',
    FRIEND_REQUEST_RECEIVED: 'friend_request_received',
    FRIEND_REQUEST_RESULT: 'friend_request_result',
    SEARCH_USER_RESULT: 'search_user_result',
    FRIEND_ONLINE: 'friend_online',
    FRIEND_OFFLINE: 'friend_offline',
    PRIVATE: 'private',
    FILE_MESSAGE: 'file_message',
    IMAGE_MESSAGE: 'image_message',
    ROOM: 'room',
    HISTORY_PRIVATE: 'history_private_result',
    HISTORY_ROOM: 'history_room_result',
    GATEWAY_ERROR: 'gateway_error',
    CALL_INVITE: 'call_invite',
    CALL_ACCEPT: 'call_accept',
    CALL_REJECT: 'call_reject',
    CALL_BUSY: 'call_busy',
    CALL_CANCEL: 'call_cancel',
    CALL_HANGUP: 'call_hangup',
    CALL_TIMEOUT: 'call_timeout',
    CALL_ERROR: 'call_error',
    WEBRTC_OFFER: 'webrtc_offer',
    WEBRTC_ANSWER: 'webrtc_answer',
    ICE_CANDIDATE: 'ice_candidate'
  })
});
